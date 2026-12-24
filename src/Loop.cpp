#include "Loop.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

const QStringList LoopStep::kTypes = {"open", "tap", "tap_at", "swipe", "type", "key", "wait", "wait_page", "wait_text"};
const QStringList LoopStep::kOnFail = {"stop", "retry", "skip"};

static constexpr int kMaxText = 500;     // see Touch.cpp
static constexpr int kMaxUrl = 4000;
static constexpr int kMaxSeconds = 3600;

static QString secondsText(double s) { return QString::number(s) + (s == 1 ? " second" : " seconds"); }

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
    if (type == "key")
        return key == "enter" ? "Press Enter" : "Press Back";
    if (type == "wait")
        return "Wait " + secondsText(seconds);
    if (type == "wait_page")
        return "Wait for an address with " + q;
    if (type == "wait_text")
        return "Wait for " + q;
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
    if (type == "tap" || type == "type" || type == "wait_page" || type == "wait_text") {
        if (type == "type" ? text.isEmpty() : text.trimmed().isEmpty())
            return "the text is empty";
        if (text.size() > kMaxText)
            return QString("the text is longer than %1 characters").arg(kMaxText);
        for (const QChar c : text)
            if (c.category() == QChar::Other_Control)
                return "the text must be a single line";
    }
    if (type == "tap" && (index < 1 || index > 1000))
        return "the match must be 1 or more";
    if (type == "tap_at" && (x < 0 || y < 0))
        return "coordinates can't be negative";
    if (type == "swipe" && direction != "up" && direction != "down")
        return "the direction must be up or down";
    if (type == "swipe" && (count < 1 || count > 100))
        return "the number of swipes must be 1 to 100";
    if (type == "key" && key != "back" && key != "enter")
        return "the key must be back or enter";
    if ((type == "wait" || type == "open" || type.startsWith("wait_")) && !(seconds >= 0 && seconds <= kMaxSeconds))
        return QString("the time must be 0 to %1 seconds").arg(kMaxSeconds);
    return {};
}

QJsonObject LoopStep::toJson() const
{
    QJsonObject o{{"type", type}};
    if (type == "open" || type == "tap" || type == "type" || type == "wait_page" || type == "wait_text")
        o["text"] = text;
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
    if (type == "key")
        o["key"] = key;
    if (type == "wait" || type == "open" || type.startsWith("wait_"))
        o["seconds"] = seconds;
    if (onFail != "stop")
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
    s.seconds = o.value("seconds").toDouble(s.type == "wait" ? 1 : 20);
    s.onFail = o.value("on_fail").toString("stop");
    return s;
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
    for (int i = 0; i < steps.size(); ++i) {
        const QString p = steps[i].problem();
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
