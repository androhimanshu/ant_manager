#include "LoopRunner.h"

#include "DeviceManager.h"
#include "Adb.h"
#include "IpHistory.h"
#include "RunHistory.h"
#include "Sound.h"
#include "Touch.h"

#include <QDateTime>
#include <QHostAddress>
#include <QPoint>
#include <QRandomGenerator>
#include <QRect>
#include <QtMath>
#include <QJsonArray>
#include <QMutexLocker>
#include <QProcess>
#include <QScopeGuard>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QUrl>
#include <QDir>
#include <QThread>

#include <signal.h>
#include <unistd.h>

#include <utility>

struct LoopRunner::Run {
    QString serial;
    Loop loop;
    QMap<QString, Loop> others;  // that it runs, as they were at the start
    QStringList names;           // of the variables that they all set
    QString name;                // of the loop whose steps are running
    int skipped = 0;             // steps, in all loops
    std::atomic<bool> stop{false};
    std::atomic<bool> ended{false};
    bool test = false;
    QString stoppedBy;   // the step that stopped it
    QStringList popups;  // of the loop that is running, and of those that run it
    QDateTime started = QDateTime::currentDateTime();
    int round = 0;
    bool lastFailed = false;  // the last step of this round, not counting ifs, was skipped
    Variables::Map variables;
    int tab = -1;  // the tab that the loop opened, if Chromium reports it
    bool switched = false;  // to another one since then
    std::atomic<bool> personDone{false};
    QString donePage;    // where a CAPTCHA is still shown although a person has completed it
};

static constexpr int kRetries = 2;
static constexpr int kRetryPauseMs = 1000;
static constexpr int kPopupPauseMs = 600;    // for one to disappear
static constexpr int kMaxPopupsAtOnce = 5;   // so that one that comes back can't block the loop
// Longer than the renewal plus the 45 s that a tap can hold up other commands. If this app
// disappears, the phone goes back to normal after that time.
static constexpr int kAwakeSeconds = 120;
static constexpr int kRenewAwakeMs = 30000;
static constexpr int kRetryAwakeMs = 3000;   // while Chromium doesn't answer, such as before the first page
static constexpr int kPollMs = 400;          // between two looks for a text
static constexpr int kCaptchaPollMs = 1000;
static constexpr int kRemindMs = 60000;      // of a CAPTCHA
static constexpr int kMinPauseMs = 500;      // so that a failing loop can't spin

LoopRunner::LoopRunner(DeviceManager *manager, QObject *parent) : QObject(parent), m_manager(manager)
{
    m_pool.setMaxThreadCount(512);  // two for each phone. They mostly wait, and a loop can run for days
}

LoopRunner::~LoopRunner()
{
    {
        QMutexLocker l(&m_lock);
        for (const auto &run : std::as_const(m_runs))
            run->stop = true;
    }
    m_pool.waitForDone();
}

bool LoopRunner::start(const QString &serial, const Loop &loop, QString *error, const Variables::Map &variables, bool test)
{
    QMap<QString, Loop> others;
    *error = LoopStore::problem(loop, variables.keys(), &others);
    if (!error->isEmpty())
        return false;
    const auto d = m_manager->get(serial);
    if (!d || !d->online()) {
        *error = d ? "device is " + d->state : QString("device not found");
        return false;
    }
    auto run = std::make_shared<Run>();
    run->serial = serial;
    run->loop = loop;
    run->others = others;
    run->names = LoopStore::variables(loop, others);
    run->name = loop.name;
    run->variables = variables;
    run->test = test;
    {
        QMutexLocker l(&m_lock);
        if (m_runs.contains(serial)) {
            *error = "a loop is already running on this phone";
            return false;
        }
        m_runs.insert(serial, run);
        m_status[serial] = QJsonObject{
            {"running", true}, {"loop", loop.name}, {"round", 1}, {"rounds", loop.rounds}, {"step", 1},
            {"steps", int(loop.steps.size())}, {"doing", ""}, {"skipped", 0}, {"condition", QJsonValue()}, {"ok", QJsonValue()},
            {"error", QJsonValue()}, {"started", QDateTime::currentDateTime().toString(Qt::ISODate)},
            {"ended", QJsonValue()},
            {"results", QJsonArray()}, {"step_started", QJsonValue()}, {"pausing", false},
            {"captcha", false},
        };
        m_steps[serial] = loop.steps;
        m_output.remove(serial);
        m_variables[serial] = variables;
    }
    emit m_manager->logMessage("info", QString("%1: loop \"%2\" started, %3")
                                           .arg(d->title(), loop.name,
                                                loop.rounds == 0 ? QString("until stopped")
                                                : loop.rounds == 1 ? QString("1 round")
                                                                   : QString("%1 rounds").arg(loop.rounds)));
    m_pool.start([this, run] {
        execute(run);
        run->ended = true;
    });
    m_pool.start([this, run] { keepAwake(run); });
    return true;
}

bool LoopRunner::stop(const QString &serial)
{
    QMutexLocker l(&m_lock);
    const auto run = m_runs.value(serial);
    if (!run)
        return false;
    run->stop = true;
    QJsonObject &s = m_status[serial];
    s["doing"] = "Stopping after this step";
    const QJsonObject copy = s;
    l.unlock();
    emit changed(serial, copy);
    m_manager->setLoop(serial, {true, false, 0, 0, "Stopping…"});
    return true;
}

void LoopRunner::personIsDone(const QString &serial)
{
    QMutexLocker l(&m_lock);
    if (const auto run = m_runs.value(serial))
        run->personDone = true;
}

bool LoopRunner::isRunning(const QString &serial) const
{
    QMutexLocker l(&m_lock);
    return m_runs.contains(serial);
}

QJsonObject LoopRunner::status(const QString &serial) const
{
    QMutexLocker l(&m_lock);
    return m_status.value(serial, QJsonObject{{"running", false}, {"loop", QJsonValue()}});
}

QList<LoopStep> LoopRunner::steps(const QString &serial) const
{
    QMutexLocker l(&m_lock);
    return m_steps.value(serial);
}

QString LoopRunner::output(const QString &serial) const
{
    QMutexLocker l(&m_lock);
    return m_output.value(serial);
}

Variables::Map LoopRunner::variables(const QString &serial) const
{
    QMutexLocker l(&m_lock);
    return m_variables.value(serial);
}

void LoopRunner::update(const Run &run, const QJsonObject &changes, bool ended)
{
    QJsonObject s;
    {
        QMutexLocker l(&m_lock);
        QJsonObject &status = m_status[run.serial];
        for (auto it = changes.begin(); it != changes.end(); ++it)
            status[it.key()] = it.value();
        s = status;
        if (ended)
            m_runs.remove(run.serial);
    }
    emit changed(run.serial, s);
    if (!s.value("running").toBool() || run.stop)
        return;
    const int rounds = s.value("rounds").toInt();
    m_manager->setLoop(run.serial, {true, s.value("captcha").toBool(),
                                    s.value("round").toInt(), rounds,
                                    QString("Round %1%2, step %3 of %4\n%5")
                                        .arg(s.value("round").toInt())
                                        .arg(rounds ? QString(" of %1").arg(rounds) : QString())
                                        .arg(s.value("step").toInt())
                                        .arg(s.value("steps").toInt())
                                        .arg(s.value("doing").toString())});
}

bool LoopRunner::sleep(const Run &run, qint64 ms) const
{
    QElapsedTimer t;
    t.start();
    while (!run.stop && t.elapsed() < ms)
        QThread::msleep(static_cast<unsigned long>(qBound(qint64(1), qint64(ms - t.elapsed()), qint64(50))));
    return !run.stop;
}

LoopRunner::Progress LoopRunner::runRounds(Run &run, const Loop &loop, bool inner)
{
    Progress progress;
    QString &error = progress.error;
    int &round = progress.round, &reruns = progress.reruns;
    bool rerun = false;  // a step asked to start again from the top
    QList<int> rerunsOf(loop.steps.size());  // by each step
    const QList<Loop::Block> blocks = loop.blocks();
    QStringList &results = progress.results;
    results.resize(loop.steps.size());
    const auto now = [] { return QDateTime::currentDateTime().toString(Qt::ISODateWithMs); };
    // Of an inner loop, status() only says what it is doing.
    const auto show = [&](const QJsonObject &changes) {
        if (!inner)
            return update(run, changes);
        if (!changes.contains("doing"))
            return;
        const QString rounds = loop.rounds > 1 ? QString(", round %1 of %2").arg(round).arg(loop.rounds) : QString();
        const QString step = changes.contains("step") ? QString(", step %1 of %2").arg(changes["step"].toInt()).arg(loop.steps.size())
                                                      : QString();
        update(run, {{"doing", QString("\"" + loop.name + "\"" + rounds + step + ": " + changes["doing"].toString())}});
    };
    const QStringList popups = run.popups;
    for (const QString &p : loop.popups)
        if (!run.popups.contains(p, Qt::CaseInsensitive))
            run.popups << p;
    const auto restore = qScopeGuard([&] { run.popups = popups; });
    while (!run.stop && error.isEmpty() && (rerun || loop.rounds == 0 || round < loop.rounds)) {
        const bool pause = round > 0 || rerun;
        if (rerun)
            round = 0;
        if (pause)
            show({{"doing", rerun ? "Pause before the rerun" : "Pause before the next round"}, {"pausing", true}, {"step_started", now()},
                          {"results", QJsonArray::fromStringList(results)}});
        rerun = false;
        if (pause && !sleep(run, qMax<qint64>(kMinPauseMs, qint64(loop.pause * 1000))))
            break;
        run.round = ++round;
        run.lastFailed = false;
        results.fill(QString());
        for (int i = 0; i < loop.steps.size() && !run.stop; ++i) {
            const LoopStep &step = loop.steps[i];
            if (step.type == "end_if")
                continue;
            if (step.type == "else") {  // the steps of the If are done
                i = blocks[i].next;
                continue;
            }
            show({{"round", round}, {"step", i + 1}, {"doing", step.describe()}, {"pausing", false},
                          {"step_started", now()}, {"results", QJsonArray::fromStringList(results)}});
            if (step.type == "rerun") {
                results[i] = "done";
                run.lastFailed = false;
                if (rerunsOf[i] >= step.count)
                    continue;  // it did so often enough
                ++rerunsOf[i];
                ++reruns;
                rerun = true;
                break;
            }
            if (step.type == "stop") {
                results[i] = "done";
                run.stoppedBy = QString("step %1").arg(i + 1) + (inner ? " of \"" + loop.name + '"' : QString());
                run.stop = true;
                break;
            }
            // What a pop-up can get in the way of.
            static const QStringList kTouches = {"tap", "tap_at", "tap_area", "tap_element", "swipe", "type", "wait_text"};
            const bool touches = kTouches.contains(step.type) || step.isRead() || step.looksAtPage();
            if (touches)
                closePopups(run);
            QString why;
            Result r = runStep(run, step, &why);
            // It can also appear in the middle of the step.
            if (r == Result::Failed && touches && step.type != "if" && !run.stop && closePopups(run) > 0)
                r = runStep(run, step, &why);
            for (int n = 0; r == Result::Failed && step.onFail == "retry" && n < kRetries; ++n) {
                if (!sleep(run, kRetryPauseMs))
                    break;
                show({{"doing", QString("%1 (try %2)").arg(step.describe()).arg(n + 2)}});
                r = runStep(run, step, &why);
            }
            results[i] = r == Result::Ok ? (step.type == "if" ? "yes" : "done") : run.stop ? "stopped" : "failed";
            if (r == Result::Ok && step.type == "if")
                show({{"condition", true}});
            else if (r == Result::Ok)
                run.lastFailed = false;
            if (r == Result::Ok || run.stop)
                continue;
            const auto d = m_manager->get(run.serial);
            if (step.type == "if" && d && d->online()) {
                results[i] = "no";
                show({{"condition", false}});
                i = blocks[i].next - 1;
                continue;
            }
            if (!d || !d->online()) {
                r = Result::PhoneGone;
                why = "the phone is not connected";
            } else if (why.isEmpty()) {
                why = "the phone did not respond";
            }
            const QString where = QString("round %1, step %2 (%3): %4").arg(round).arg(i + 1).arg(step.describe(), why);
            if (r == Result::PhoneGone || step.onFail != "skip") {
                error = where;
                break;
            }
            results[i] = "skipped";
            run.lastFailed = true;
            update(run, {{"skipped", ++run.skipped}});
            emit m_manager->logMessage("info", QString("%1: skipped %2").arg(run.serial, where));
        }
    }
    return progress;
}

// Runs another loop, and only returns once it has ended.
LoopRunner::Result LoopRunner::runLoop(Run &run, const LoopStep &step, QString *error)
{
    const auto it = run.others.constFind(step.text);
    if (it == run.others.constEnd()) {
        *error = "there is no loop named \"" + step.text + "\"";
        return Result::Failed;
    }
    const QString name = std::exchange(run.name, step.text);
    const int round = run.round;
    const Progress p = runRounds(run, *it, true);
    run.name = name;
    run.round = round;
    *error = p.error;
    if (!run.stop)
        emit m_manager->logMessage("info", QString("%1: loop \"%2\", run by \"%3\", %4")
                                               .arg(run.serial, step.text, name, p.error.isEmpty() ? QString("finished") : "failed in " + p.error));
    return p.error.isEmpty() && !run.stop ? Result::Ok : Result::Failed;
}

void LoopRunner::execute(const std::shared_ptr<Run> &run)
{
    const Loop &loop = run->loop;
    const Progress progress = runRounds(*run, loop, false);
    const QString &error = progress.error;
    const int round = progress.round, reruns = progress.reruns, skipped = run->skipped;
    const bool stopped = run->stop && error.isEmpty();
    const bool ok = error.isEmpty() && !stopped;
    const auto d = m_manager->get(run->serial);
    const QString title = d ? d->title() : run->serial;
    const QString summary = !error.isEmpty() ? "failed in " + error
                            : stopped ? QString("stopped %1in round %2").arg(run->stoppedBy.isEmpty() ? QString() : "by " + run->stoppedBy + ' ').arg(qMax(1, round))
                                      : QString("finished, %1 round%2").arg(round).arg(round == 1 ? "" : "s");
    const QString extra = (reruns ? QString(", rerun %1 time%2").arg(reruns).arg(reruns == 1 ? "" : "s") : QString())
                          + (skipped ? QString(", %1 skipped").arg(skipped) : QString());
    // Before the loop counts as ended, as the next one could change the screen.
    if (!run->test)
        remember(*run, progress, !error.isEmpty() ? "failed" : stopped ? "stopped" : "finished",
                 summary.left(1).toUpper() + summary.mid(1) + extra);
    update(*run, {{"running", false}, {"ok", ok}, {"pausing", false}, {"captcha", false}, {"results", QJsonArray::fromStringList(progress.results)}, {"stopped", stopped},
                  {"doing", QString(summary.left(1).toUpper() + summary.mid(1) + extra)},
                  {"error", error.isEmpty() ? QJsonValue() : QJsonValue(error)},
                  {"ended", QDateTime::currentDateTime().toString(Qt::ISODate)}}, true);
    m_manager->setLoop(run->serial, {false, !error.isEmpty(), 0, 0,
                                     !error.isEmpty() ? QString("Loop failed. Details are in the log.")
                                                      : "Loop " + QString(stopped ? "stopped" : "finished") + " at "
                                                            + QDateTime::currentDateTime().toString("HH:mm") + "."});
    emit m_manager->logMessage(!error.isEmpty() ? "fault" : "ok",
                               QString("%1: loop \"%2\" %3%4").arg(title, loop.name, summary, extra));
    if (!stopped)
        emit finished(run->serial, ok);
    if (!stopped && !run->test)
        emit runEnded(loop.name, title, ok, summary.left(1).toUpper() + summary.mid(1) + extra);
}

void LoopRunner::keepAwake(const std::shared_ptr<Run> &run)
{
    bool told = false, awake = false;
    while (!run->ended) {
        const bool ok = Touch::keepAwake(run->serial, kAwakeSeconds).ok;
        awake |= ok;
        const auto d = m_manager->get(run->serial);
        // Chromium reports its page, so it runs, but doesn't know the command.
        if (!ok && !awake && !told && !run->ended && d && d->online() && d->page.known && d->page.foreground) {
            told = true;
            emit m_manager->logMessage("info", d->title() + ": this Chromium build can't keep the screen on. The loop stops "
                                                            "if the phone turns it off, so set a long screen timeout");
        }
        QElapsedTimer t;
        t.start();
        while (!run->ended && t.elapsed() < (ok || told ? kRenewAwakeMs : kRetryAwakeMs))
            QThread::msleep(50);
    }
    // Unless another loop has started in the meantime.
    if (awake && !isRunning(run->serial))
        Touch::keepAwake(run->serial, 0);
}

void LoopRunner::remember(const Run &run, const Progress &progress, const QString &result, const QString &summary)
{
    const auto d = m_manager->get(run.serial);
    RunHistory::Entry e;
    e.started = run.started;
    e.ended = QDateTime::currentDateTime();
    e.loop = run.loop.name;
    e.serial = run.serial;
    e.phone = d ? d->title() : run.serial;
    e.result = result;
    e.round = progress.round;
    e.rounds = run.loop.rounds;
    e.skipped = run.skipped;
    e.summary = summary;
    QByteArray picture;
    QString error;
    // The phone can have been unplugged, which is then why it failed.
    if (result == "failed" && m_failurePictures && d && d->online())
        picture = Adb::screenshot(run.serial, &error);
    if (!error.isEmpty())
        emit m_manager->logMessage("info", QString("%1: no picture of the failure, %2").arg(e.phone, error));
    error.clear();
    if (!RunHistory::add(e, picture, &error))
        emit m_manager->logMessage("fault", "The run history could not be saved: " + error);
    emit historyChanged();
}

// ----------------------------------------------------------------- steps
LoopRunner::Result LoopRunner::runStep(Run &run, const LoopStep &original, QString *error)
{
    const LoopStep step = original.expanded(values(run), run.round);
    *error = step.problem(true);
    if (!error->isEmpty()) {
        if (step.type == "if")  // which then answers no
            emit m_manager->logMessage("fault", QString("%1: %2: %3").arg(run.serial, original.describe(), *error));
        return Result::Failed;
    }
    if (step.type == "set")
        return set(run, step, error);
    if (step.type == "open")
        return open(run, step, error);
    if (step.type == "open_random") {
        const auto d = m_manager->get(run.serial);
        emit m_manager->logMessage("info", QString("%1: opens %2").arg(d ? d->title() : run.serial, step.text.left(200)));
        setVariable(run, "random_site", LoopStep::siteOf(step.text));
        return open(run, step, error);
    }
    if (step.type == "tap")
        return touch(run, "tap", {{"text", step.text}, {"index", QString::number(step.index)}}, error);
    if (step.type == "tap_at")
        return touch(run, "tap", {{"x", QString::number(step.x)}, {"y", QString::number(step.y)}}, error);
    if (step.type == "tap_element")
        return touch(run, "tap", {{"element", step.id}}, error);
    if (step.type == "tap_area")
        return tapArea(run, step, error);
    if (step.type == "type")
        return touch(run, "type", {{"text", step.text}}, error);
    if (step.type == "swipe") {
        for (int i = 0; i < step.count && !run.stop; ++i) {
            if (i > 0 && !sleep(run, 400))
                break;
            const Result r = touch(run, "swipe", {{"direction", step.direction}}, error);
            if (r != Result::Ok)
                return r;
        }
        return Result::Ok;
    }
    if (step.type == "key")
        return m_manager->pressKey(run.serial, step.key, error) ? Result::Ok : Result::Failed;
    if (step.type == "command")
        return command(run, step, error);
    if (step.type == "loop")
        return runLoop(run, step, error);
    if (step.type == "name_tab")
        return nameTab(run, step, error);
    if (step.isTab())
        return switchTab(run, step, error);
    if (step.type == "wait_battery")
        return waitForBattery(run, step, error);
    if (step.type == "wait_captcha")
        return waitForPerson(run, qCeil(step.seconds), error);
    if (step.type == "store_ip")
        return storeIp(run, error);
    if (step.type == "sound")
        return sound(run, step, error);
    if (step.type == "wait") {
        sleep(run, qint64(step.seconds * 1000));
        return Result::Ok;
    }

    if (step.type == "if")
        return condition(run, step, error);
    return waitFor(run, step.type == "wait_page" ? "page" : "text", step.text, step.seconds, error);
}

Variables::Map LoopRunner::values(const Run &run) const
{
    Variables::Map v = run.variables;
    const auto d = m_manager->get(run.serial);
    const QDateTime now = QDateTime::currentDateTime();
    v["round"] = QString::number(run.round);
    v["loop"] = run.name;
    v["phone"] = d ? Variables::clean(d->title()) : QString();
    v["serial"] = v["serial_no"] = run.serial;
    v["url"] = d ? Variables::clean(d->page.url) : QString();
    v["title"] = d ? Variables::clean(d->page.title) : QString();
    v["date"] = now.toString("yyyy-MM-dd");
    v["time"] = now.toString("HH:mm");
    return v;
}

// The same way as Chromium chooses a point when it taps a text: evenly in an ellipse,
// as corners can be round, and not at the very edge, as a tap can drift a little.
static QPoint randomPoint(const QRect &area)
{
    constexpr double kMargin = 20;  // pixels
    auto *random = QRandomGenerator::global();
    const double angle = random->generateDouble() * 2 * M_PI, distance = qSqrt(random->generateDouble());
    auto along = [&](int start, int size, double part) {
        const double half = size / 2.0 - qMin(kMargin, size / 4.0);
        return qBound(start, qRound(start + (size - 1) / 2.0 + half * distance * part), start + size - 1);
    };
    return {along(area.x(), area.width(), qCos(angle)), along(area.y(), area.height(), qSin(angle))};
}

LoopRunner::Result LoopRunner::tapArea(Run &run, const LoopStep &step, QString *error)
{
    const auto tap = [&](QPoint p) {
        return touch(run, "tap", {{"x", QString::number(p.x())}, {"y", QString::number(p.y())}}, error);
    };
    if (step.element.isEmpty())
        return tap(randomPoint(step.area()));

    // Something else can be there now, so look for the element first.
    int status = 0;
    const QJsonObject r = m_manager->touch(run.serial, "list", {}, "loop", &status);
    if (!r.value("ok").toBool()) {
        *error = r.value("error").toString();
        return Result::Failed;
    }
    QList<QRect> areas;
    QJsonObject element;
    double best = 0.3;  // how much the two have to be the same place, 0 to 1
    for (const QJsonValue &v : r.value("elements").toArray()) {
        const QJsonObject e = v.toObject();
        if (e.value("kind").toString() != step.element || e.value("state").toString() != "visible")
            continue;
        QList<QRect> its;
        double same = 0;
        for (const QJsonValue &b : e.value("areas").toArray()) {
            const QJsonObject o = b.toObject();
            const QRect a(o["left"].toInt(), o["top"].toInt(), o["right"].toInt() - o["left"].toInt(), o["bottom"].toInt() - o["top"].toInt());
            const QRect both = a & step.area();
            const double shared = double(both.width()) * both.height();
            if (both.isValid())
                same = qMax(same, shared / (double(a.width()) * a.height() + double(step.width) * step.height - shared));
            if (a.isValid())
                its << a;
        }
        if (same > best) {
            best = same;
            areas = its;
            element = e;
        }
    }
    if (areas.isEmpty()) {
        *error = "there is no " + step.element + " at this place now";
        return Result::Failed;
    }
    if (element.value("disabled").toBool()) {
        *error = "the " + step.element + " is disabled";
        return Result::Failed;
    }
    // Something can cover a part of it. A link over two lines has two areas.
    double total = 0;
    for (const QRect &a : std::as_const(areas))
        total += double(a.width()) * a.height();
    for (int i = 0; i < 8 && !run.stop; ++i) {
        double at = QRandomGenerator::global()->generateDouble() * total;
        QRect area = areas.last();
        for (const QRect &a : std::as_const(areas)) {
            at -= double(a.width()) * a.height();
            if (at < 0) {
                area = a;
                break;
            }
        }
        const QPoint p = randomPoint(area);
        const QString there = m_manager->touch(run.serial, "at", {{"x", QString::number(p.x())}, {"y", QString::number(p.y())}}, "loop", &status)
                                  .value("reply").toString();
        const QString name = element.value("name").toString();
        if (there.startsWith(step.element + (name.isEmpty() ? QString(" with no name") : " \"" + name + '"')))
            return tap(p);
    }
    if (run.stop)
        return Result::Failed;
    return tap({element.value("x").toInt(), element.value("y").toInt()});  // where Chromium knows that it can be tapped
}

int LoopRunner::tabOf(const QString &serial, const QString &id) const
{
    QMutexLocker l(&m_lock);
    return m_tabs.value(serial).value(id.trimmed().toLower(), -1);
}

void LoopRunner::setTab(const QString &serial, const QString &id, int tab)
{
    QMutexLocker l(&m_lock);
    if (tab < 0)
        m_tabs[serial].remove(id.trimmed().toLower());
    else
        m_tabs[serial][id.trimmed().toLower()] = tab;
}

// Asks now, as the page that was reported last can be of the tab before.
int LoopRunner::openTab(Run &run, QString *error)
{
    int status = 0;
    const QJsonObject r = m_manager->touch(run.serial, "tabs", {}, "loop", &status);
    for (const auto &t : r.value("tabs").toArray())
        if (t.toObject().value("current").toBool())
            return t.toObject().value("id").toInt(-1);
    *error = r.value("ok").toBool() ? QString("no tab is open") : r.value("error").toString();
    return -1;
}

LoopRunner::Result LoopRunner::nameTab(Run &run, const LoopStep &step, QString *error)
{
    const int tab = openTab(run, error);
    if (tab < 0)
        return Result::Failed;
    setTab(run.serial, step.text, tab);
    return Result::Ok;
}

LoopRunner::Result LoopRunner::switchTab(Run &run, const LoopStep &step, QString *error)
{
    QHash<QString, QString> params{{"number", QString::number(step.index)}};
    if (step.isTabText())
        params = {{"text", step.text}, {"index", QString::number(step.index)}};
    int status = 0;
    if (step.isTabId()) {
        const int tab = tabOf(run.serial, step.text);
        if (tab < 0) {
            *error = "no tab was opened with the ID \"" + step.text.trimmed() + "\" on this phone";
            return Result::Failed;
        }
        params = {{"id", QString::number(tab)}};
    }
    if (step.isOpenTab()) {
        const int tab = openTab(run, error);
        if (tab < 0)
            return Result::Failed;
        params = {{"id", QString::number(tab)}};
    }
    const QJsonObject r = m_manager->touch(run.serial, step.type, params, "loop", &status);
    if (!r.value("ok").toBool()) {
        *error = r.value("error").toString();
        if (step.isTabId() && error->startsWith("there is no such tab")) {
            *error = "the tab with the ID \"" + step.text.trimmed() + "\" is no longer open";
            setTab(run.serial, step.text, -1);
        }
        return Result::Failed;
    }
    run.switched = true;
    const bool closes = step.type == "close_tab";
    if (closes && step.isTabId())
        setTab(run.serial, step.text, -1);
    // The next steps need the new page, and not the one before.
    static const QRegularExpression rx(", id (\\d+)$");
    const int id = rx.match(r.value("reply").toString()).captured(1).toInt();
    QElapsedTimer t;
    t.start();
    do {
        const auto d = m_manager->get(run.serial);
        if (!d || !d->online())
            return Result::PhoneGone;
        if (d->page.known && (d->page.tab == id) != closes)
            return Result::Ok;
    } while (sleep(run, 50) && t.elapsed() < (closes ? 5 : step.seconds) * 1000);
    if (closes)  // Chromium said that it did
        return run.stop ? Result::Failed : Result::Ok;
    *error = QString("the tab did not appear within %1 s").arg(step.seconds);
    return Result::Failed;
}

// Looks the address up now, as the one on the dashboard can be a minute old.
LoopRunner::Result LoopRunner::storeIp(Run &run, QString *error)
{
    const QString ip = m_manager->checkPublicIp(run.serial);
    const auto d = m_manager->get(run.serial);
    if (!d || !d->online())
        return Result::PhoneGone;
    if (ip.isEmpty()) {
        *error = "the public IP is unknown" + (d->ipError.isEmpty() ? QString() : ", " + d->ipError);
        return Result::Failed;
    }
    const bool added = IpHistory::add(run.serial, d->title(), ip, error);
    if (!error->isEmpty()) {
        *error = "the public IP could not be stored, " + *error;
        return Result::Failed;
    }
    if (added)
        emit m_manager->ipHistoryChanged();
    emit m_manager->logMessage("ok", QString("%1: public IP %2 %3").arg(d->title(), ip, added ? "stored" : "is already stored"));
    return Result::Ok;
}

int LoopRunner::closePopups(Run &run)
{
    int closed = 0;
    for (int i = 0; i < run.popups.size() && closed < kMaxPopupsAtOnce && !run.stop; ++i) {
        const QString text = run.popups[i];
        int status = 0;
        const QJsonObject r = m_manager->touch(run.serial, "find", {{"text", text}}, "loop", &status);
        const QJsonObject e = r.value("elements").toArray().first().toObject();
        // Only a button with exactly this name. "Close" is not "Close account".
        if (e.value("name").toString().compare(text.simplified(), Qt::CaseInsensitive) != 0
            || e.value("state").toString() != "visible" || e.value("disabled").toBool())
            continue;
        QString error;
        if (touch(run, "tap", {{"text", text}}, &error) != Result::Ok)
            continue;
        ++closed;
        emit m_manager->logMessage("info", QString("%1: closed a pop-up with \"%2\"").arg(run.serial, text));
        sleep(run, kPopupPauseMs);
        i = -1;  // another one can have been behind it
    }
    return closed;
}

// The names that the usual ones have in English: reCAPTCHA, hCaptcha and Cloudflare. LIST only
// has what can be tapped, so a text that merely mentions them isn't mistaken for one.
LoopRunner::Captcha LoopRunner::findCaptcha(Run &run, bool anywhere)
{
    const auto d = m_manager->get(run.serial);
    if (!d || !d->online() || (d->page.known && !d->page.foreground))
        return Captcha::Unknown;
    // Cloudflare's page in front of a site.
    if (d->page.known && d->page.title.startsWith("Just a moment", Qt::CaseInsensitive))
        return Captcha::Shown;
    int status = 0;
    const QJsonObject r = m_manager->touch(run.serial, "list", anywhere ? Touch::Params{{"all", "true"}} : Touch::Params{}, "loop", &status);
    if (!r.value("ok").toBool())
        return Captcha::Unknown;
    static const QRegularExpression names("\\b(?:not a robot|verify (?:that )?you are human|i am human|get a new challenge|get an audio challenge)\\b",
                                          QRegularExpression::CaseInsensitiveOption);
    bool shown = false, ticked = false;
    for (const QJsonValue &v : r.value("elements").toArray()) {
        const QJsonObject e = v.toObject();
        const QString state = e.value("state").toString();
        if (e.value("kind").toString() == "link" || state == "hidden" || (!anywhere && state == "off screen")
            || !e.value("name").toString().contains(names))
            continue;
        shown = true;
        ticked |= e.value("selected").toBool();
    }
    if (!shown)
        return Captcha::None;
    // The box stays on the page once it is ticked.
    if (ticked)
        return Captcha::Done;
    // Chromium builds that don't report ticks: there may be a text for screen readers.
    const QJsonObject done = m_manager->touch(run.serial, "find", {{"text", "You are verified"}}, "loop", &status);
    return done.value("elements").toArray().isEmpty() ? Captcha::Shown : Captcha::Done;
}

bool LoopRunner::needsPerson(Run &run)
{
    if (findCaptcha(run, false) != Captcha::Shown)
        return false;
    const auto d = m_manager->get(run.serial);
    return !d || run.donePage != QString::number(d->page.tab) + ' ' + d->page.url;
}

LoopRunner::Result LoopRunner::waitForPerson(Run &run, int seconds, QString *error)
{
    if (!needsPerson(run))
        return Result::Ok;
    run.donePage.clear();
    run.personDone = false;
    const auto d = m_manager->get(run.serial);
    const QString title = d ? d->title() : run.serial;
    const QString limit = seconds % 60 ? QString("%1 s").arg(seconds) : QString("%1 minute%2").arg(seconds / 60).arg(seconds == 60 ? "" : "s");
    const QJsonValue doing = status(run.serial).value("doing");
    const auto restore = qScopeGuard([&] { update(run, {{"captcha", false}, {"doing", doing}}); });
    emit m_manager->logMessage("info", QString("%1: a CAPTCHA appeared. Complete it on the phone within %2").arg(title, limit));

    const qint64 limitMs = seconds * 1000LL;
    QElapsedTimer t;
    t.start();
    qint64 reminded = -kRemindMs;
    int gone = 0;  // looks in a row. A page that is just loading shows nothing for a moment
    while (true) {
        if (run.stop)
            return Result::Failed;
        const auto now = m_manager->get(run.serial);
        if (!now || !now->online())
            return Result::PhoneGone;
        if (run.personDone) {
            run.donePage = QString::number(now->page.tab) + ' ' + now->page.url;
            break;
        }
        const Captcha c = findCaptcha(run, true);
        if (c == Captcha::Done)
            break;
        gone = c == Captcha::None ? gone + 1 : 0;
        if (gone >= 2)
            break;
        if (t.elapsed() >= limitMs) {
            *error = "a CAPTCHA appeared, and nobody completed it within " + limit;
            return Result::Failed;
        }
        if (t.elapsed() - reminded >= kRemindMs) {
            reminded = t.elapsed();
            emit personNeeded(run.serial);
        }
        const qint64 left = (limitMs - t.elapsed() + 999) / 1000;
        update(run, {{"captcha", true}, {"doing", QString("CAPTCHA: complete it on the phone, %1:%2 left").arg(left / 60).arg(left % 60, 2, 10, QChar('0'))}});
        sleep(run, qBound(qint64(1), limitMs - t.elapsed(), qint64(kCaptchaPollMs)));
    }
    emit m_manager->logMessage("ok", QString("%1: the CAPTCHA is done, the loop goes on").arg(title));
    return Result::Ok;
}

LoopRunner::Result LoopRunner::waitForBattery(Run &run, const LoopStep &step, QString *error)
{
    const int wanted = LoopStep::toPercent(step.text);
    QElapsedTimer t;
    t.start();
    int level = -1;
    do {
        const auto d = m_manager->get(run.serial);
        if (!d || !d->online())
            return Result::PhoneGone;
        level = d->battery;
        if (level >= wanted)
            return Result::Ok;
    } while (sleep(run, 500) && t.elapsed() < step.seconds * 1000);
    *error = QString("gave up after %1 s, the battery %2").arg(step.seconds).arg(level < 0 ? QString("level is unknown")
                                                                                          : QString("is at %1%").arg(level));
    return Result::Failed;
}

// Loops don't get to know addresses of the network: see "Read from the page" in the user guide.
static bool hasIpAddress(const QString &text)
{
    static const QRegularExpression v4("(?<![\\d.])(?:(?:25[0-5]|2[0-4]\\d|1?\\d?\\d)\\.){3}(?:25[0-5]|2[0-4]\\d|1?\\d?\\d)(?![\\d.]*\\d)");
    static const QRegularExpression v6("[0-9A-Fa-f:]*:[0-9A-Fa-f:]*:[0-9A-Fa-f:.]*");
    if (text.contains(v4))
        return true;
    for (auto it = v6.globalMatch(text); it.hasNext();) {
        const QString part = it.next().captured();
        if (part.size() > 5 && QHostAddress(part).protocol() == QAbstractSocket::IPv6Protocol)
            return true;
    }
    return false;
}

LoopRunner::Result LoopRunner::readPage(Run &run, const LoopStep &step, QString *error, QString *value)
{
    const QString label = step.text.simplified();
    // The value on its own: what separates it from its label is not part of it.
    const auto plain = [](const QString &s) {
        static const QRegularExpression separator("^[\\s:=]+");
        return QString(s).remove(separator).simplified();
    };
    QElapsedTimer t;
    t.start();
    do {
        const auto d = m_manager->get(run.serial);
        if (!d || !d->online())
            return Result::PhoneGone;
        int status = 0;
        const QJsonObject r = m_manager->touch(run.serial, "find", {{"text", step.text}}, "loop", &status);
        const QJsonObject e = r.value("elements").toArray().first().toObject();
        *error = r.value("error").toString();
        if (!e.isEmpty() && e.value("state").toString() != "hidden") {
            const QString name = e.value("name").toString().simplified();
            const qsizetype at = name.indexOf(label, 0, Qt::CaseInsensitive);
            *value = plain(at < 0 ? name : name.mid(at + label.size()));
            // The value can also be an element of its own, to the right. Not below: that
            // could be something else, and a wrong value is worse than none.
            const QJsonObject box = e.value("areas").toArray().first().toObject();
            if (value->isEmpty() && e.value("state").toString() == "visible") {
                const int y = (box["top"].toInt() + box["bottom"].toInt()) / 2, right = box["right"].toInt();
                QList<QPoint> points;
                for (int dx : {20, 60, 140, 260, 420, 620})
                    points << QPoint(right + dx, y);
                static const QRegularExpression what("^(?!Chromium )[^\"]* \"(.*)\"(?: \\([^\"]*\\))?(?: id [-0-9a-f]+)?$");
                for (const QPoint &p : std::as_const(points)) {
                    if (run.stop || !value->isEmpty())
                        break;
                    const QJsonObject there = m_manager->touch(run.serial, "at", {{"x", QString::number(p.x())}, {"y", QString::number(p.y())}},
                                                               "loop", &status);
                    const QString text = what.match(there.value("reply").toString()).captured(1).simplified();
                    if (!text.contains(label, Qt::CaseInsensitive))
                        *value = plain(text);
                }
            }
            if (hasIpAddress(*value)) {
                value->clear();
                *error = "it is an IP address, which loops can't read";
                return Result::Failed;
            }
            if (!value->isEmpty())
                return Result::Ok;
            *error = e.value("state").toString() == "visible" ? "the page shows it, but no text after it"
                                                              : "there is no text right after it, and what is next to it can only be read on the screen";
        }
    } while (sleep(run, kPollMs) && t.elapsed() < step.seconds * 1000);
    *error = QString("gave up after %1 s, %2").arg(step.seconds).arg(*error);
    return Result::Failed;
}

LoopRunner::Result LoopRunner::set(Run &run, const LoopStep &step, QString *error)
{
    const QString name = step.name.toLower();
    QString value = step.text;
    if (step.from == "add") {
        double number = 0, more = 0;
        const QString before = run.variables.value(name);
        if (!before.isEmpty() && !Variables::toNumber(before, &number)) {
            *error = "its value \"" + before.left(60) + "\" is not a number";
            return Result::Failed;
        }
        Variables::toNumber(step.text, &more);
        value = Variables::fromNumber(number + more);
    } else if (step.isRead()) {
        const Result r = readPage(run, step, error, &value);
        if (r != Result::Ok)
            return r;
    } else if (step.from == "command") {
        const Result r = command(run, step, error, &value);
        if (r != Result::Ok)
            return r;
    }
    setVariable(run, name, value);
    return Result::Ok;
}

void LoopRunner::setVariable(Run &run, const QString &name, const QString &value)
{
    run.variables[name] = Variables::clean(value);
    {
        QMutexLocker l(&m_lock);
        m_variables[run.serial] = run.variables;
    }
    update(run, {});  // shows it
}

LoopRunner::Result LoopRunner::condition(Run &run, const LoopStep &step, QString *error)
{
    auto answer = [](bool yes) { return yes ? Result::Ok : Result::Failed; };
    if (step.check == "failed")
        return answer(run.lastFailed);
    if (step.check == "round")
        return answer(LoopStep::isRound(run.round, step.text));
    if (step.check == "time")
        return answer(LoopStep::isTime(QTime::currentTime(), step.text));
    if (step.check == "command")
        return command(run, step, error);
    if (step.check == "battery") {
        const auto d = m_manager->get(run.serial);
        return answer(d && d->battery >= 0 && d->battery < LoopStep::toPercent(step.text));
    }
    if (step.checksTab()) {
        const int tab = step.hasTabId() ? tabOf(run.serial, step.text) : -1;
        bool open = false;
        if (tab >= 0 || !step.hasTabId()) {
            int status = 0;
            const QJsonObject r = m_manager->touch(run.serial, "tabs", {}, "loop", &status);
            if (!r.value("ok").toBool()) {  // says nothing about the tab
                *error = r.value("error").toString();
                return Result::Failed;
            }
            // Finds the same tabs as Chromium does for switching.
            const QString text = step.text.trimmed();
            for (const auto &v : r.value("tabs").toArray()) {
                const QJsonObject t = v.toObject();
                open |= step.hasTabId()      ? t.value("id").toInt(-1) == tab
                        : step.isTabNumber() ? t.value("number").toInt() == step.index
                                             : t.value("url").toString().contains(text, Qt::CaseInsensitive)
                                                   || t.value("title").toString().contains(text, Qt::CaseInsensitive);
            }
        }
        return answer(open == (step.check == "tab"));
    }
    if (step.check == "variable")
        return answer(Variables::compare(values(run).value(step.name.toLower()), step.compare, step.text));
    if (step.check == "captcha") {
        QElapsedTimer t;
        t.start();
        do {
            const auto d = m_manager->get(run.serial);
            if (!d || !d->online())
                return Result::PhoneGone;
            if (needsPerson(run))
                return Result::Ok;
        } while (sleep(run, kPollMs) && t.elapsed() < step.seconds * 1000);
        return Result::Failed;
    }
    return waitFor(run, step.check, step.isById() ? step.id : step.text, step.seconds, error);
}

LoopRunner::Result LoopRunner::waitFor(Run &run, const QString &check, const QString &text, double seconds,
                                       QString *error)
{
    QElapsedTimer t;
    t.start();
    QString last;
    const bool byId = check.endsWith("element"), onPage = byId || check.endsWith("text");
    do {
        const auto d = m_manager->get(run.serial);
        if (!d || !d->online())
            return Result::PhoneGone;
        if (!onPage) {
            const Page &p = d->page;
            // A blank page or a local file is not another site.
            if (p.known && (check == "site"       ? LoopStep::isSite(p.url, text)
                            : check == "not_site" ? LoopStep::isWebsite(p.url) && !LoopStep::isSite(p.url, text)
                            : check == "not_page" ? !p.url.isEmpty() && !p.url.contains(text, Qt::CaseInsensitive)
                            : check == "title"    ? p.title.contains(text, Qt::CaseInsensitive)
                            : check == "front"    ? p.foreground
                                                  : p.url.contains(text, Qt::CaseInsensitive)))
                return Result::Ok;
            last = !p.known ? "Chromium is not connected" : "the address is still " + p.url.left(200);
        } else {
            int status = 0;
            const QJsonObject r = m_manager->touch(run.serial, "find", {{byId ? "element" : "text", text}}, "loop", &status);
            const QJsonArray found = r.value("elements").toArray();
            // Things like closed menus are in the page too, but not shown.
            const bool shown = !found.isEmpty() && found.first().toObject().value("state").toString() != "hidden";
            // Other errors, such as Chromium being closed, say nothing about it.
            const QString why = r.value("error").toString();
            const bool absent = !shown && (!found.isEmpty() || why.endsWith("was not found") || why.startsWith("there is no element with"));
            if (check.startsWith("not_") ? absent : shown)
                return Result::Ok;
            last = found.isEmpty() ? r.value("error").toString() : QString("it is on the page, but hidden");
        }
    } while (sleep(run, onPage ? kPollMs : 100) && t.elapsed() < seconds * 1000);
    *error = QString("gave up after %1 s, %2").arg(seconds).arg(last);
    return Result::Failed;
}

LoopRunner::Result LoopRunner::touch(Run &run, const QString &command, const QHash<QString, QString> &params,
                                     QString *error)
{
    int status = 0;
    const QJsonObject r = m_manager->touch(run.serial, command, params, "loop", &status);
    if (r.value("ok").toBool())
        return Result::Ok;
    *error = r.value("error").toString();
    return Result::Failed;
}

// Runs a command of the user in a shell on this computer.
LoopRunner::Result LoopRunner::command(Run &run, const LoopStep &step, QString *error, QString *output)
{
    // The page is passed as variables. In the command itself, its address or
    // title could contain other commands.
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const auto d = m_manager->get(run.serial);
    for (const QString &name : run.names)  // also those without a value yet
        env.insert("ANT_" + name.toUpper(), QString());
    const Variables::Map all = values(run);
    for (auto it = all.begin(); it != all.end(); ++it)
        env.insert("ANT_" + it.key().toUpper(), it.value());

    QProcess p;
    p.setProcessEnvironment(env);
    p.setWorkingDirectory(QDir::homePath());
    p.setStandardInputFile(QProcess::nullDevice());
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.setChildProcessModifier([] { ::setpgid(0, 0); });  // to end it with everything it started
    QElapsedTimer t;
    t.start();
    p.start("bash", {"-c", step.text});
    if (!p.waitForStarted(5000)) {
        *error = "could not start bash: " + p.errorString();
        return Result::Failed;
    }
    const pid_t group = pid_t(p.processId());
    QByteArray out;
    auto read = [&] { out = (out + p.readAll()).right(20000); };
    bool late = false;
    while (!p.waitForFinished(50) && p.state() != QProcess::NotRunning) {
        read();
        late = t.elapsed() >= step.seconds * 1000;
        if (!late && !run.stop)
            continue;
        ::kill(-group, SIGTERM);
        if (!p.waitForFinished(2000)) {
            ::kill(-group, SIGKILL);
            p.waitForFinished(2000);
        }
        break;
    }
    read();

    const QString text = QString::fromUtf8(out).trimmed();
    {
        QMutexLocker l(&m_lock);
        m_output[run.serial] = text;
    }
    const QString brief = text.size() > 500 ? "…" + text.right(500) : text;
    if (run.stop)
        return Result::Failed;
    const bool ok = !late && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    const bool asked = step.type == "if";  // then failing is an answer
    emit m_manager->logMessage(ok ? "ok" : asked ? "info" : "fault", QString("%1: command %2 after %3 s%4")
                                                        .arg(d ? d->title() : run.serial, ok ? "finished" : "failed")
                                                        .arg(t.elapsed() / 1000.0, 0, 'f', 1)
                                                        .arg(brief.isEmpty() ? QString() : ": " + brief));
    if (ok) {
        if (output)
            *output = text;
        return Result::Ok;
    }
    const QString last = text.section('\n', -1).left(200);
    *error = late ? QString("it did not finish within %1 s").arg(step.seconds)
             : p.exitStatus() != QProcess::NormalExit ? QString("the command was ended by a signal")
                                                      : QString("exit code %1%2").arg(p.exitCode()).arg(last.isEmpty() ? QString() : ", " + last);
    return Result::Failed;
}

LoopRunner::Result LoopRunner::sound(Run &run, const LoopStep &step, QString *error)
{
    QString program;
    QStringList args;
    if (!Sound::command(step.text, -1, &program, &args, error))
        return Result::Failed;
    // While something more important plays, or a sound of another loop, this one is skipped.
    const quint64 claim = Sound::claim(Sound::kStepPriority);
    if (!claim)
        return Result::Ok;
    const auto done = qScopeGuard([claim] { Sound::release(claim); });
    for (int i = 0; i < step.count && !run.stop && Sound::holds(claim); ++i) {
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(program, args);
        if (!p.waitForStarted(5000)) {
            *error = "could not start the sound player: " + p.errorString();
            return Result::Failed;
        }
        while (!p.waitForFinished(20) && p.state() != QProcess::NotRunning) {
            if (!run.stop && Sound::holds(claim))
                continue;
            p.kill();
            p.waitForFinished(2000);
            return run.stop ? Result::Failed : Result::Ok;
        }
        if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
            *error = "the sound could not be played: "
                     + QString::fromUtf8(p.readAll()).trimmed().section('\n', -1).left(200);
            return Result::Failed;
        }
    }
    return Result::Ok;
}

// Empties the tab first. Otherwise the next steps could find what they look for
// on the old page, for example the result of the previous round.
// Chromium shows the address as the title until it knows the title, or if there is none.
static bool isAddressAsTitle(const Page &p)
{
    auto plain = [](const QString &s) {
        static const QRegularExpression around("^(https?://)?(www\\.)?|/$");
        return QUrl::fromPercentEncoding(s.toUtf8()).remove(around);
    };
    return plain(p.title) == plain(p.url);
}

LoopRunner::Result LoopRunner::open(Run &run, const LoopStep &step, QString *error)
{
    static const QString kBlank = QStringLiteral("about:blank");
    auto waitUntil = [&](double seconds, auto condition) {
        QElapsedTimer t;
        t.start();
        do {
            const auto d = m_manager->get(run.serial);
            if (d && d->page.known && d->page.foreground && condition(d->page))
                return true;
        } while (sleep(run, 50) && t.elapsed() < seconds * 1000);
        return false;
    };
    // Go back to the loop's own tab, or the one with the id, or a new one could be opened in every round.
    const bool hasId = !step.tabId.trimmed().isEmpty();
    int tab = hasId ? tabOf(run.serial, step.tabId) : run.tab;
    if (tab >= 0 && (hasId || run.switched)) {
        int status = 0;
        const QJsonObject r = m_manager->touch(run.serial, "tab", {{"id", QString::number(tab)}}, "loop", &status);
        const bool shown = r.value("ok").toBool() && waitUntil(5, [&](const Page &p) { return p.tab == tab; });
        if (hasId && !shown)  // it can have been closed
            tab = -1;
    }
    run.switched = hasId;
    run.donePage.clear();
    const bool newTab = hasId && tab < 0;
    const int before = m_manager->get(run.serial).value_or(Device{}).page.tab;
    if (!m_manager->openUrl(run.serial, kBlank, tab, error, newTab))
        return Result::Failed;
    // Chromium may have to start first.
    if (!waitUntil(15, [&](const Page &p) { return p.url == kBlank && (!newTab || p.tab != before); })) {
        *error = "Chromium did not open. Is the phone unlocked, and is it the build that reports its page?";
        return Result::Failed;
    }
    if (const auto d = m_manager->get(run.serial))
        tab = d->page.tab;
    if (hasId)
        setTab(run.serial, step.tabId, tab);
    else
        run.tab = tab;
    if (!m_manager->openUrl(run.serial, step.text, tab, error))
        return Result::Failed;
    // The title is set when the new page arrives. Until then it is empty, still that of the
    // blank page, or the address. The address stays if the page has no title.
    QElapsedTimer untitled;
    if (!waitUntil(step.seconds, [&](const Page &p) {
            if (p.url.isEmpty() || p.url == kBlank || p.title.isEmpty() || p.title == kBlank)
                return false;
            if (!isAddressAsTitle(p))
                return true;
            if (!untitled.isValid())
                untitled.start();
            return untitled.elapsed() >= 2000;
        })) {
        *error = QString("the page did not load within %1 s").arg(step.seconds);
        return Result::Failed;
    }
    return Result::Ok;
}
