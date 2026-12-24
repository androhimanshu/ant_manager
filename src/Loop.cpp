#include "Loop.h"

#include "Sound.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

const QStringList LoopStep::kTypes = {"open", "tap", "tap_at", "swipe", "type", "key", "wait", "wait_page", "wait_text",
                                      "command", "sound", "if", "else", "end_if"};
const QStringList LoopStep::kChecks = {"site", "not_site", "page", "not_page", "title", "text", "not_text",
                                       "front", "failed", "round", "time", "command"};
const QStringList LoopStep::kOnFail = {"stop", "retry", "skip"};

static constexpr int kMaxText = 500;     // see Touch.cpp
static constexpr int kMaxUrl = 4000;
static constexpr int kMaxSeconds = 3600;

static QString secondsText(double s) { return QString::number(s) + (s == 1 ? " second" : " seconds"); }

// "https://www.Example.com/a" -> "example.com". Empty if it isn't a site.
static QString siteOf(const QString &text)
{
    const QString t = text.trimmed();
    QString host = QUrl(t.contains("://") ? t : "https://" + t).host().toLower();
    return host.startsWith("www.") ? host.mid(4) : host;
}

static QStringList siteList(const QString &text)
{
    static const QRegularExpression separator("[,;\\s]+");
    return text.split(separator, Qt::SkipEmptyParts);
}

bool LoopStep::isSite(const QString &url, const QString &sites)
{
    const QString host = siteOf(url);
    for (const QString &site : siteList(sites)) {
        const QString wanted = siteOf(site);
        if (!wanted.isEmpty() && (host == wanted || host.endsWith('.' + wanted)))
            return true;
    }
    return false;
}

bool LoopStep::isRound(int round, const QString &text, bool *valid)
{
    static const QRegularExpression rx("^(?:(\\d{1,6})(?:\\s*-\\s*(\\d{1,6}))?|every\\s+(\\d{1,6}))$",
                                       QRegularExpression::CaseInsensitiveOption);
    bool match = false, ok = !text.trimmed().isEmpty();
    for (const QString &part : text.split(',')) {
        const auto m = rx.match(part.trimmed());
        const int every = m.captured(3).toInt(), from = m.captured(1).toInt();
        const int to = m.captured(2).isEmpty() ? from : m.captured(2).toInt();
        if (!m.hasMatch() || (every == 0 && (from == 0 || to < from)))
            ok = false;
        else if (every ? round % every == 0 : round >= from && round <= to)
            match = true;
    }
    if (valid)
        *valid = ok;
    return ok && match;
}

bool LoopStep::isTime(const QTime &time, const QString &text, bool *valid)
{
    const QStringList parts = text.split('-');
    const QTime from = QTime::fromString(parts.value(0).trimmed(), "H:mm"), to = QTime::fromString(parts.value(1).trimmed(), "H:mm");
    const bool ok = parts.size() == 2 && from.isValid() && to.isValid() && from != to;
    if (valid)
        *valid = ok;
    // The end is not included. A range can go past midnight.
    return ok && (from < to ? time >= from && time < to : time >= from || time < to);
}

bool LoopStep::isWebsite(const QString &url)
{
    return url.startsWith("https://", Qt::CaseInsensitive) || url.startsWith("http://", Qt::CaseInsensitive);
}

QString LoopStep::describe(bool showTyped) const
{
    const QString q = '"' + (text.size() > 60 ? text.left(60) + "…" : text) + '"';
    if (type == "open")
        return "Open " + (text.size() > 60 ? text.left(60) + "…" : text);
    if (type == "tap")
        return "Tap " + q + (index > 1 ? QString(" (match %1)").arg(index) : QString());
    if (type == "tap_at")
        return QString("Tap at %1, %2").arg(x).arg(y);
    if (type == "swipe")
        return "Swipe " + direction + (count > 1 ? QString(" %1 times").arg(count) : QString());
    if (type == "type")
        return showTyped ? "Type " + q : QString("Type %1 character%2").arg(text.size()).arg(text.size() == 1 ? "" : "s");
    if (type == "command")
        return showTyped ? "Run " + q : QString("Run a command on this computer");
    if (type == "sound")
        return "Play " + Sound::name(text) + (count > 1 ? QString(" %1 times").arg(count) : QString());
    if (type == "key")
        return key == "enter" ? "Press Enter" : "Press Back";
    if (type == "wait")
        return "Wait " + secondsText(seconds);
    if (type == "wait_page")
        return "Wait for an address with " + q;
    if (type == "wait_text")
        return "Wait for " + q;
    if (type == "if") {
        if (check == "front")
            return "If Chromium is in front";
        if (check == "failed")
            return "If the step before failed";
        if (check == "round")
            return "If the round is " + text;
        if (check == "time")
            return "If the time is " + text;
        if (check == "command")
            return showTyped ? "If this succeeds: " + q.mid(1, q.size() - 2) : QString("If a command succeeds");
        static const QHash<QString, QString> words = {
            {"site", "If the site is "},          {"not_site", "If the site is not in "},
            {"page", "If the address has "},      {"not_page", "If the address doesn't have "},
            {"title", "If the title has "},       {"text", "If the page shows "},
            {"not_text", "If the page doesn't show "},
        };
        return words.value(check, "If ") + q;
    }
    if (type == "else")
        return "Else";
    if (type == "end_if")
        return "End if";
    return "Unknown step " + type;
}

QString LoopStep::problem() const
{
    if (!kTypes.contains(type))
        return "unknown type \"" + type + "\"";
    if (!kOnFail.contains(onFail))
        return "on_fail must be stop, retry or skip";
    if (type == "open") {
        const QUrl url(text, QUrl::StrictMode);
        if (text.size() > kMaxUrl || !url.isValid() || url.host().isEmpty()
            || (url.scheme() != "https" && url.scheme() != "http"))
            return "the address must start with https:// or http://";
    }
    if (type == "tap" || type == "type" || type == "wait_page" || type == "wait_text"
        || (type == "if" && checkHasText()) || type == "command") {
        if (type == "type" ? text.isEmpty() : text.trimmed().isEmpty())
            return "the text is empty";
        const int most = type == "command" || (type == "if" && (check.endsWith("site") || check == "command")) ? kMaxUrl : kMaxText;
        if (text.size() > most)
            return QString("the text is longer than %1 characters").arg(most);
        for (const QChar c : text)
            if (c.category() == QChar::Other_Control)
                return "the text must be a single line";
    }
    if (type == "if" && !kChecks.contains(check))
        return "check must be one of " + kChecks.join(", ");
    bool valid = true;
    if (type == "if" && check == "round" && (isRound(1, text, &valid), !valid))
        return "the round must look like 1, 4-6 or every 10";
    if (type == "if" && check == "time" && (isTime({}, text, &valid), !valid))
        return "the time must look like 09:00-17:30";
    if (type == "if" && check.endsWith("site")) {
        const QStringList sites = siteList(text);
        if (sites.isEmpty())
            return "the list of sites is empty";
        for (const QString &site : sites)
            if (siteOf(site).isEmpty())
                return "\"" + site.left(60) + "\" does not look like example.com";
    }
    if (type == "tap" && (index < 1 || index > 1000))
        return "the match must be 1 or more";
    if (type == "tap_at" && (x < 0 || y < 0))
        return "coordinates can't be negative";
    if (type == "swipe" && direction != "up" && direction != "down")
        return "the direction must be up or down";
    if (type == "sound") {
        const QString p = Sound::problem(text);
        if (!p.isEmpty() || text == "none")
            return p.isEmpty() ? QString("choose a sound") : p;
        if (count < 1 || count > 100)
            return "the number of times must be 1 to 100";
    }
    if (type == "swipe" && (count < 1 || count > 100))
        return "the number of swipes must be 1 to 100";
    if (type == "key" && key != "back" && key != "enter")
        return "the key must be back or enter";
    if ((type == "wait" || type == "open" || type == "if" || type == "command" || type.startsWith("wait_")) && !(seconds >= 0 && seconds <= kMaxSeconds))
        return QString("the time must be 0 to %1 seconds").arg(kMaxSeconds);
    return {};
}

QJsonObject LoopStep::toJson() const
{
    QJsonObject o{{"type", type}};
    if (type == "open" || type == "tap" || type == "type" || type == "wait_page" || type == "wait_text"
        || (type == "if" && checkHasText()) || type == "command" || type == "sound")
        o["text"] = text;
    if (type == "if")
        o["check"] = check;
    if (type == "tap" && index != 1)
        o["index"] = index;
    if (type == "tap_at") {
        o["x"] = x;
        o["y"] = y;
    }
    if (type == "swipe") {
        o["direction"] = direction;
        o["count"] = count;
    }
    if (type == "sound")
        o["count"] = count;
    if (type == "key")
        o["key"] = key;
    if (type == "wait" || type == "open" || (type == "if" && checkWaits()) || type == "command"
        || type.startsWith("wait_"))
        o["seconds"] = seconds;
    if (onFail != "stop" && !isBlock())
        o["on_fail"] = onFail;
    return o;
}

LoopStep LoopStep::fromJson(const QJsonObject &o)
{
    LoopStep s;
    s.type = o.value("type").toString();
    s.text = o.value("text").toString();
    s.index = o.value("index").toInt(1);
    s.x = o.value("x").toInt(-1);
    s.y = o.value("y").toInt(-1);
    s.direction = o.value("direction").toString("up");
    s.count = o.value("count").toInt(1);
    s.key = o.value("key").toString("back");
    s.seconds = o.value("seconds").toDouble(s.type == "wait" ? 1 : s.type == "if" ? 5 : s.type == "command" ? 30 : 20);
    s.check = o.value("check").toString("site");
    s.onFail = o.value("on_fail").toString("stop");
    return s;
}

QList<Loop::Block> Loop::blocks() const
{
    QList<Block> list(steps.size());
    QList<int> open;  // the ifs around the current step
    for (int i = 0; i < steps.size(); ++i) {
        const QString &t = steps[i].type;
        const bool closes = t == "else" || t == "end_if";
        if (closes && open.isEmpty()) {
            list[i].problem = "there is no If above it";
            continue;
        }
        list[i].depth = int(open.size()) - (closes ? 1 : 0);
        if (t == "if") {
            open << i;
            list[i].parts << i;
        } else if (closes) {
            Block &start = list[open.last()];
            if (t == "else" && start.parts.size() > 1) {
                list[i].problem = "the If already has an Else";
                continue;
            }
            start.parts << i;
            if (t == "end_if") {
                const QList<int> parts = start.parts;
                start.next = parts.size() == 3 ? parts[1] + 1 : i;
                for (int p : parts)
                    list[p].parts = parts;
                if (parts.size() == 3)
                    list[parts[1]].next = i;
                open.removeLast();
            }
        }
    }
    for (int i : open)
        list[i].problem = "its End if is missing";
    return list;
}

QString Loop::problem() const
{
    if (steps.isEmpty())
        return "the loop has no steps";
    if (steps.size() > kMaxSteps)
        return QString("the loop has more than %1 steps").arg(kMaxSteps);
    if (rounds < 0 || rounds > kMaxRounds)
        return QString("rounds must be 0 to %1").arg(kMaxRounds);
    if (!(pause >= 0 && pause <= kMaxSeconds))
        return QString("the pause must be 0 to %1 seconds").arg(kMaxSeconds);
    const QList<Block> nested = blocks();
    for (int i = 0; i < steps.size(); ++i) {
        const QString p = steps[i].problem().isEmpty() ? nested[i].problem : steps[i].problem();
        if (!p.isEmpty())
            return QString("step %1: %2").arg(i + 1).arg(p);
    }
    return {};
}

QJsonObject Loop::toJson() const
{
    QJsonArray a;
    for (const LoopStep &s : steps)
        a.append(s.toJson());
    return {{"name", name}, {"rounds", rounds}, {"pause", pause}, {"steps", a}};
}

Loop Loop::fromJson(const QJsonObject &o)
{
    Loop l;
    l.name = o.value("name").toString();
    l.rounds = o.value("rounds").toInt(1);
    l.pause = o.value("pause").toDouble(2);
    for (const auto &v : o.value("steps").toArray())
        l.steps << LoopStep::fromJson(v.toObject());
    return l;
}

namespace LoopStore {

QString directory()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/ant_manager/loops";
}

QString nameProblem(const QString &name)
{
    if (name.trimmed().isEmpty())
        return "the loop needs a name";
    if (name != name.trimmed() || name.size() > 60)
        return "the name must have up to 60 characters, without spaces around it";
    return {};
}

// Percent-encoded, so that no name can point outside the directory.
static QString path(const QString &name)
{
    return directory() + '/' + QString::fromLatin1(QUrl::toPercentEncoding(name, " ", ".")) + ".json";
}

QStringList names()
{
    QStringList list;
    for (const QString &f : QDir(directory()).entryList({"*.json"}, QDir::Files))
        list << QUrl::fromPercentEncoding(f.chopped(5).toLatin1());
    list.sort(Qt::CaseInsensitive);
    return list;
}

bool load(const QString &name, Loop *loop, QString *error)
{
    QFile f(path(name));
    if (!nameProblem(name).isEmpty() || !f.open(QIODevice::ReadOnly)) {
        *error = "there is no loop named \"" + name + "\"";
        return false;
    }
    QJsonParseError e;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &e);
    if (!doc.isObject()) {
        *error = "the file of loop \"" + name + "\" is damaged: " + e.errorString();
        return false;
    }
    *loop = Loop::fromJson(doc.object());
    loop->name = name;  // the file may have been copied
    return true;
}

bool save(const Loop &loop, QString *error)
{
    *error = nameProblem(loop.name);
    if (!error->isEmpty())
        return false;
    QDir().mkpath(directory());
    QSaveFile f(path(loop.name));  // keeps the old file if writing fails
    if (f.open(QIODevice::WriteOnly)) {
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);  // may contain typed text
        f.write(QJsonDocument(loop.toJson()).toJson());
        if (f.commit())
            return true;
    }
    *error = "could not save the loop: " + f.errorString();
    return false;
}

bool remove(const QString &name) { return QFile::remove(path(name)); }

} // namespace LoopStore
