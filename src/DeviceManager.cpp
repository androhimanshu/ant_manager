#include "DeviceManager.h"

#include "IpHistory.h"

#include "Adb.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutexLocker>
#include <QPointer>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QThread>
#include <algorithm>
#include <thread>
#include <vector>

const QStringList DeviceManager::kActions = {"toggle", "enable", "disable", "cycle"};

static qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }

// Re-check a known public IP this often, and retry an unknown one this often.
static constexpr qint64 kIpMaxAgeMs = 60 * 1000;
static constexpr qint64 kIpRetryMs = 20 * 1000;

DeviceManager::DeviceManager(QObject *parent) : QObject(parent)
{
    // Workers mostly sit waiting on adb, so generous limits are cheap.
    m_pool.setMaxThreadCount(64);
    m_ipPool.setMaxThreadCount(64);
    if (qApp)
        connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { m_stopping.storeRelease(1); }, Qt::DirectConnection);
}

DeviceManager::~DeviceManager()
{
    // Let running actions finish so no phone is left in airplane mode, and so
    // none of them touches m_ipPool after it is gone.
    m_stopping.storeRelease(1);
    m_pool.clear();
    m_pool.waitForDone();
    m_ipPool.clear();
    m_ipPool.waitForDone();
}

DeviceList DeviceManager::snapshot() const
{
    QMutexLocker l(&m_lock);
    DeviceList list = m_devices.values();
    std::sort(list.begin(), list.end(), [](const Device &a, const Device &b) {
        if (a.online() != b.online())
            return a.online();
        int c = QString::compare(a.title(), b.title(), Qt::CaseInsensitive);
        return c != 0 ? c < 0 : a.serial < b.serial;
    });
    return list;
}

std::optional<Device> DeviceManager::get(const QString &serial) const
{
    QMutexLocker l(&m_lock);
    auto it = m_devices.constFind(serial);
    if (it == m_devices.constEnd())
        return std::nullopt;
    return *it;
}

void DeviceManager::setPage(const QString &serial, const Page &page)
{
    {
        QMutexLocker l(&m_lock);
        auto it = m_devices.find(serial);
        if (it != m_devices.end()) {
            if (it->page == page)
                return;
            it->page = page;
        } else if (page.known) {
            return;
        }  // else the phone was unplugged: tell those who follow its page
    }
    emit pageChanged(serial, page);
    emitDevices();
}

void DeviceManager::setLoop(const QString &serial, const LoopInfo &loop)
{
    {
        QMutexLocker l(&m_lock);
        auto it = m_devices.find(serial);
        if (it == m_devices.end())
            return;
        it->loop = loop;
    }
    emitDevices();
}

void DeviceManager::setCycleDelay(double s)
{
    QMutexLocker l(&m_lock);
    m_cycleDelay = s;
}

double DeviceManager::cycleDelay() const
{
    QMutexLocker l(&m_lock);
    return m_cycleDelay;
}

void DeviceManager::emitDevices() { emit devicesChanged(snapshot()); }

std::shared_ptr<QMutex> DeviceManager::deviceLock(const QString &serial)
{
    QMutexLocker l(&m_lock);
    auto &p = m_devLocks[serial];
    if (!p)
        p = std::make_shared<QMutex>();
    return p;
}

void DeviceManager::setBusy(const QString &serial, bool busy, const QString &text)
{
    {
        QMutexLocker l(&m_lock);
        auto it = m_devices.find(serial);
        if (it != m_devices.end()) {
            it->busy = busy;
            it->busyText = text;
        }
    }
    emitDevices();
}

// --------------------------------------------------------------- refresh
void DeviceManager::refresh()
{
    if (!m_refreshing.testAndSetAcquire(0, 1))
        return;
    auto release = qScopeGuard([this] { m_refreshing.storeRelease(0); });

    QString error;
    if (IpHistory::removeExpired(&error))
        emit ipHistoryChanged();
    else if (!error.isEmpty())
        emit logMessage("fault", "Old public IPs could not be deleted: " + error);
    error.clear();
    const QList<Adb::Entry> found = Adb::listDevices(&error);
    if (!error.isEmpty()) {
        emit logMessage("fault", error);
        return;
    }

    QStringList targets;
    {
        QMutexLocker l(&m_lock);
        QSet<QString> seen;
        for (const Adb::Entry &e : found) {
            seen.insert(e.serial);
            auto it = m_devices.find(e.serial);
            if (it == m_devices.end()) {
                Device d;
                d.serial = e.serial;
                d.model = e.model;
                it = m_devices.insert(e.serial, d);
                emit logMessage("info", QString("Phone found: %1 (%2)").arg(e.serial, e.state));
            } else if (it->state != e.state) {
                emit logMessage("info", QString("%1: %2, was %3").arg(it->title(), e.state, it->state));
            }
            it->state = e.state;
            it->transport = e.transport;
        }
        for (auto it = m_devices.begin(); it != m_devices.end();) {
            if (!seen.contains(it.key())) {
                emit logMessage("fault", QString("Phone disconnected: %1").arg(it->title()));
                it = m_devices.erase(it);
            } else {
                if (it->online() && !it->busy)
                    targets << it.key();
                ++it;
            }
        }
    }

    // Read every phone's details in parallel.
    std::vector<Adb::Info> infos(targets.size());
    {
        std::vector<std::thread> threads;
        for (int i = 0; i < targets.size(); ++i)
            threads.emplace_back([&, i] { infos[i] = Adb::deviceInfo(targets[i]); });
        for (auto &t : threads)
            t.join();
    }

    QStringList needIp;
    {
        QMutexLocker l(&m_lock);
        const qint64 now = nowMs();
        for (int i = 0; i < targets.size(); ++i) {
            auto it = m_devices.find(targets[i]);
            const Adb::Info &info = infos[i];
            if (it == m_devices.end() || it->busy || !info.ok)
                continue;
            it->manufacturer = info.manufacturer;
            it->model = info.model;
            it->android = info.android;
            it->sdk = info.sdk;
            it->airplane = info.airplane;
            it->battery = info.battery;
            it->charging = info.charging;
            if (it->airplane == 1) {
                it->publicIp.clear();
                it->ipError = "airplane mode";
            } else if (it->airplane == 0 && !it->ipChecking) {
                const qint64 age = now - it->ipCheckedAt;
                if (age > (it->publicIp.isEmpty() ? kIpRetryMs : kIpMaxAgeMs))
                    needIp << it.key();
            }
        }
    }
    emitDevices();
    for (const QString &s : needIp)
        checkPublicIpAsync(s, 0);
}

// ------------------------------------------------------------- public IP
QString DeviceManager::checkPublicIp(const QString &serial, int waitSeconds)
{
    QElapsedTimer t;
    t.start();
    const qint64 window = qint64(waitSeconds) * 1000;

    // Claim the check for this phone. If another check is already running,
    // wait for it; if it found an address we're done, otherwise run our own
    // attempts (so a quick routine check can't cut a post-airplane wait short).
    for (;;) {
        {
            QMutexLocker l(&m_lock);
            auto it = m_devices.find(serial);
            if (it == m_devices.end() || !it->online())
                return {};
            if (!it->ipChecking) {
                it->ipChecking = true;
                it->ipReconnecting = waitSeconds > 0;
                break;
            }
        }
        QThread::msleep(250);
        if (m_stopping.loadAcquire() || t.elapsed() > window + 60000)
            return {};
        auto d = get(serial);
        if (d && !d->ipChecking && !d->publicIp.isEmpty())
            return d->publicIp;
    }
    emitDevices();

    QString ip, err;
    for (;;) {
        ip = Adb::publicIp(serial, &err);
        if (!ip.isEmpty() || t.elapsed() >= window || m_stopping.loadAcquire())
            break;
        auto d = get(serial);
        if (!d || !d->online() || d->airplane == 1)
            break;  // phone gone or airplane mode back on: stop waiting
        QThread::sleep(2);
    }

    // A lookup that failed because airplane mode came on while it ran (for
    // example a cycle started mid-check) is expected, not a fault.
    bool airplaneMeanwhile = false;
    if (ip.isEmpty()) {
        auto d = get(serial);
        airplaneMeanwhile = (d && (d->busy || d->airplane == 1)) || Adb::getAirplane(serial) == 1;
        if (airplaneMeanwhile)
            err = "airplane mode";
    }

    QString old, oldErr, title;
    {
        QMutexLocker l(&m_lock);
        auto it = m_devices.find(serial);
        if (it != m_devices.end()) {
            old = it->publicIp;
            oldErr = it->ipError;
            title = it->title();
            it->ipChecking = false;
            it->ipReconnecting = false;
            it->ipCheckedAt = nowMs();
            it->publicIp = ip;
            it->ipError = ip.isEmpty() ? err : QString();
        }
    }
    if (!ip.isEmpty() && ip != old) {
        emit logMessage("info", old.isEmpty()
                                    ? QString("%1: public IP %2").arg(title, ip)
                                    : QString("%1: public IP changed from %2 to %3").arg(title, old, ip));
    } else if (ip.isEmpty() && !airplaneMeanwhile && err != oldErr) {
        emit logMessage("fault", QString("%1: public IP check failed, %2").arg(title, err));
    }
    emitDevices();
    return ip;
}

// --------------------------------------------------------------- actions
bool DeviceManager::runAction(const QString &serial, const QString &action, double delay,
                              QString *message, int *finalState)
{
    if (action == "cycle") {
        if (!Adb::setAirplane(serial, true, message)) {
            *finalState = Adb::getAirplane(serial);
            return false;
        }
        // scans skip busy phones, so show the airplane-on phase ourselves
        {
            QMutexLocker l(&m_lock);
            auto it = m_devices.find(serial);
            if (it != m_devices.end())
                it->airplane = 1;
        }
        emitDevices();
        const double wait = delay >= 0 ? delay : cycleDelay();
        emit logMessage("info", QString("%1: airplane mode on, waiting %2 s").arg(serial).arg(wait));
        QElapsedTimer waited;
        waited.start();
        while (waited.elapsed() < qint64(wait * 1000) && !m_stopping.loadAcquire())
            QThread::msleep(static_cast<unsigned long>(qBound(qint64(1), qint64(wait * 1000) - waited.elapsed(), qint64(100))));
        const bool ok = Adb::setAirplane(serial, false, message);
        *finalState = Adb::getAirplane(serial);
        return ok;
    }
    bool target;
    if (action == "toggle") {
        const int cur = Adb::getAirplane(serial);
        if (cur < 0) {
            *message = "could not read airplane state";
            *finalState = -1;
            return false;
        }
        target = cur == 0;
    } else {
        target = action == "enable";
    }
    const bool ok = Adb::setAirplane(serial, target, message);
    *finalState = ok ? int(target) : Adb::getAirplane(serial);
    return ok;
}

QJsonObject DeviceManager::perform(const QString &serial, const QString &actionIn, double delay,
                                   bool beep, const QString &source, bool waitIp)
{
    const QString action = actionIn.toLower();
    QJsonObject res{{"serial", serial}, {"action", action}, {"ok", false}};
    if (!kActions.contains(action)) {
        res["error"] = "unknown action, use toggle, enable, disable or cycle";
        return res;
    }
    auto dev = get(serial);
    if (!dev) {
        res["error"] = "device not found";
        return res;
    }
    if (!dev->online()) {
        res["error"] = "device is " + dev->state;
        return res;
    }

    static const QMap<QString, QString> busyText{{"toggle", "Toggling…"}, {"enable", "Turning on…"},
                                                 {"disable", "Turning off…"}, {"cycle", "Cycling…"}};
    QElapsedTimer timer;
    timer.start();
    QString message;
    int finalState = -1;
    bool ok;
    QString ipBefore;
    {
        auto lock = deviceLock(serial);
        QMutexLocker dl(lock.get());
        ipBefore = get(serial).value_or(Device{}).publicIp;
        setBusy(serial, true, busyText.value(action));
        ok = runAction(serial, action, delay, &message, &finalState);
        setBusy(serial, false);
    }

    res["ok"] = ok;
    res["device"] = dev->title();
    res["airplane"] = finalState < 0 ? QJsonValue() : QJsonValue(finalState == 1);
    res["method"] = ok ? QJsonValue(message) : QJsonValue();
    res["error"] = ok ? QJsonValue() : QJsonValue(message);
    res["duration_ms"] = timer.elapsed();
    res["source"] = source;
    res["public_ip_before"] = ipBefore.isEmpty() ? QJsonValue() : QJsonValue(ipBefore);

    {
        QMutexLocker l(&m_lock);
        auto it = m_devices.find(serial);
        if (it != m_devices.end()) {
            if (finalState >= 0)
                it->airplane = finalState;
            it->lastAction = action;
            it->lastOk = ok ? 1 : 0;
            it->lastTime = nowMs();
            it->lastMessage = ok ? QString("Airplane mode %1").arg(finalState == 1 ? "on" : "off") : message;
            ok ? ++it->actionsOk : ++it->actionsFailed;
            if (finalState == 1) {
                it->publicIp.clear();
                it->ipError = "airplane mode";
            }
        }
    }
    QJsonObject evt = res;
    evt["beep"] = beep;
    emit actionFinished(evt);
    emitDevices();

    // Network is back: find out which public IP the phone got.
    if (ok && finalState == 0 && !m_stopping.loadAcquire()) {
        if (waitIp) {
            const QString ip = checkPublicIp(serial, 30);
            res["public_ip"] = ip.isEmpty() ? QJsonValue() : QJsonValue(ip);
        } else {
            checkPublicIpAsync(serial, 30);
        }
    }
    return res;
}

QJsonObject DeviceManager::performMany(QStringList serials, const QString &action, double delay,
                                       const QString &source)
{
    if (serials.isEmpty()) {
        for (const Device &d : snapshot())
            if (d.online())
                serials << d.serial;
    }
    QJsonObject res{{"action", action}};
    if (serials.isEmpty()) {
        res["ok"] = false;
        res["error"] = "no online devices";
        res["total"] = 0;
        emit batchFinished(res);
        return res;
    }
    std::vector<QJsonObject> results(serials.size());
    {
        std::vector<std::thread> threads;
        for (int i = 0; i < serials.size(); ++i)
            threads.emplace_back([&, i] {
                results[i] = perform(serials[i], action, delay, false, source, false);
            });
        for (auto &t : threads)
            t.join();
    }
    QJsonArray arr;
    int succeeded = 0;
    for (const auto &r : results) {
        arr.append(r);
        succeeded += r.value("ok").toBool();
    }
    res["ok"] = succeeded == int(results.size());
    res["succeeded"] = succeeded;
    res["total"] = int(results.size());
    res["results"] = arr;
    emit batchFinished(res);
    return res;
}

// ----------------------------------------------------------------- touch
QJsonObject DeviceManager::touch(const QString &serial, const QString &command, const Touch::Params &params,
                                 const QString &source, int *status)
{
    QJsonObject res{{"serial", serial}, {"command", command}, {"ok", false}};
    auto fail = [&](int code, const QString &error) {
        *status = code;
        res["error"] = error;
        return res;
    };
    QString error;
    const QString shellCommand = Touch::shellCommand(command, params, &error);
    if (shellCommand.isEmpty())
        return fail(400, error);
    auto dev = get(serial);
    if (!dev)
        return fail(404, "device not found");
    if (!dev->online())
        return fail(409, "device is " + dev->state);

    const bool input = Touch::isInput(command);
    QElapsedTimer timer;
    timer.start();
    Touch::Reply reply;
    {
        // The same lock as airplane mode: one thing at a time on each phone.
        auto lock = deviceLock(serial);
        QMutexLocker dl(lock.get());
        if (m_stopping.loadAcquire())
            return fail(409, "Ant Manager is closing");
        if (input)
            setBusy(serial, true, command == "tap" ? "Tapping…" : command == "swipe" ? "Swiping…"
                                  : command == "tab" ? "Switching tabs…" : command == "close_tab" ? "Closing a tab…" : "Typing…");
        reply = Touch::run(serial, shellCommand);
        // Chromium answers when the input starts, and refuses commands until it ends.
        QElapsedTimer waited;
        waited.start();
        while (waited.elapsed() < reply.inputMs + 50 && reply.inputMs > 0 && !m_stopping.loadAcquire())
            QThread::msleep(20);
        if (input)
            setBusy(serial, false);
    }

    // Older builds don't know ids, and miss the text or the coordinates instead.
    if (!reply.ok && !params.value("element").isEmpty()
        && (reply.text.startsWith("x and y must") || reply.text.startsWith("text must not be empty")))
        reply.text = "this Chromium build has no element IDs. Install a newer one";

    *status = reply.ok ? 200 : reply.notReady ? 409 : 500;
    res["ok"] = reply.ok;
    res["device"] = dev->title();
    res["error"] = reply.ok ? QJsonValue() : QJsonValue(reply.text);
    res["reply"] = reply.ok ? QJsonValue(reply.text) : QJsonValue();
    res["duration_ms"] = timer.elapsed();
    res["source"] = source;
    if (command == "list" || command == "find")
        res["elements"] = Touch::parseElements(reply.ok ? reply.text : QString());
    if (command == "tabs")
        res["tabs"] = QJsonDocument::fromJson(reply.ok ? reply.text.toUtf8() : QByteArray()).array();
    if (input)
        emit touchFinished(res);
    return res;
}

// Runs a shell command that changes something on the phone.
bool DeviceManager::runInput(const QString &serial, const QString &busyText, const QString &shellCommand,
                             QString *error)
{
    const auto d = get(serial);
    if (!d || !d->online()) {
        *error = "the phone is not connected";
        return false;
    }
    auto lock = deviceLock(serial);
    QMutexLocker dl(lock.get());
    if (m_stopping.loadAcquire()) {
        *error = "Ant Manager is closing";
        return false;
    }
    setBusy(serial, true, busyText);
    const Adb::Result r = Adb::shell(serial, shellCommand);
    setBusy(serial, false);
    // `am` reports most problems in its output only.
    const QString out = r.out + '\n' + r.err;
    static const QRegularExpression problem("^(Error|Exception|java\\.)", QRegularExpression::MultilineOption);
    if (r.started && !r.timedOut && r.code == 0 && !out.contains(problem))
        return true;
    *error = r.timedOut || !r.started ? r.err : out.trimmed().section('\n', -1).left(200);
    return false;
}

bool DeviceManager::openUrl(const QString &serial, const QString &url, int tab, QString *error, bool newTab)
{
    // Chromium reuses the tab that it opened for the same application id, but
    // only until text is typed in it. After that, it has to be told which tab.
    // It checks the address too, so that no other tab is ever overwritten.
    QString reuse;
    const auto d = get(serial);
    if (newTab)
        reuse = " --ez create_new_tab true";
    else if (d && tab >= 0 && d->page.tab == tab)
        reuse = QString(" --ei REUSE_TAB_MATCHING_ID %1 --es REUSE_TAB_ORIGINAL_URL ").arg(tab) + Touch::quoted(d->page.url);
    return runInput(serial, "Opening a page…",
                    "am start -a android.intent.action.VIEW -p org.chromium.chrome"
                    " --es com.android.browser.application_id ant_manager" + reuse + " -d " + Touch::quoted(url) + " 2>&1",
                    error);
}

bool DeviceManager::pressKey(const QString &serial, const QString &key, QString *error)
{
    // Unlike taps, keys go to whatever app is in front.
    const auto d = get(serial);
    if (d && d->online() && !(d->page.known && d->page.foreground)) {
        *error = "Chromium is not in the foreground";
        return false;
    }
    return runInput(serial, "Pressing a key…",
                    QString("input keyevent ") + (key == "enter" ? "KEYCODE_ENTER" : "KEYCODE_BACK"), error);
}

// ----------------------------------------------------------------- async
void DeviceManager::refreshAsync()
{
    m_pool.start([this] { refresh(); });
}

void DeviceManager::performAsync(const QString &serial, const QString &action)
{
    m_pool.start([=] { perform(serial, action); });
}

void DeviceManager::performManyAsync(const QString &action)
{
    m_pool.start([=] { performMany({}, action); });
}

void DeviceManager::touchAsync(const QString &serial, const QString &command, const Touch::Params &params,
                               QObject *context, std::function<void(const QJsonObject &)> done)
{
    m_pool.start([this, serial, command, params, done, context = QPointer<QObject>(context)] {
        int status = 0;
        const QJsonObject r = touch(serial, command, params, "gui", &status);
        QMetaObject::invokeMethod(this, [context, done, r] {
            if (context)
                done(r);
        }, Qt::QueuedConnection);
    });
}

void DeviceManager::screenshotAsync(const QString &serial, QObject *context,
                                    std::function<void(const QByteArray &, const QString &)> done)
{
    m_pool.start([this, serial, done, context = QPointer<QObject>(context)] {
        QString error;
        const QByteArray png = Adb::screenshot(serial, &error);
        QMetaObject::invokeMethod(this, [context, done, png, error] {
            if (context)
                done(png, error);
        }, Qt::QueuedConnection);
    });
}

void DeviceManager::pictureAsync(const QString &serial, QObject *context,
                                 std::function<void(const QImage &, const QString &)> done)
{
    m_pool.start([this, serial, done, context = QPointer<QObject>(context)] {
        QString error;
        const QImage picture = QImage::fromData(Adb::screenshot(serial, &error), "PNG");
        if (picture.isNull() && error.isEmpty())
            error = "the phone sent a picture that can't be read";
        QMetaObject::invokeMethod(this, [context, done, picture, error] {
            if (context)
                done(picture, error);
        }, Qt::QueuedConnection);
    });
}

void DeviceManager::inputAsync(const QString &serial, const QString &busyText, const QString &shellCommand, QObject *context,
                               std::function<void(const QString &)> done)
{
    m_pool.start([this, serial, busyText, shellCommand, done, context = QPointer<QObject>(context)] {
        QString error;
        runInput(serial, busyText, shellCommand, &error);
        QMetaObject::invokeMethod(this, [context, done, error] {
            if (context)
                done(error);
        }, Qt::QueuedConnection);
    });
}

void DeviceManager::checkPublicIpAsync(const QString &serial, int waitSeconds)
{
    m_ipPool.start([=] { checkPublicIp(serial, waitSeconds); });
}
