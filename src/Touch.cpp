#include "Touch.h"

#include "Adb.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QRegularExpression>

namespace Touch {

const QStringList kCommands = {"list", "find", "at", "tap", "swipe", "type", "tabs", "tab", "close_tab"};

// Typing takes 210 ms per character, and the phone is reserved meanwhile.
static constexpr int kMaxText = 500;

// Chromium gives up after 45 s. It answers each broadcast within 6 s, if only to
// say that it is still working.
static constexpr int kTimeoutMs = 20000, kGiveUpMs = 65000;

// In the foreground queue of Android. Other apps can block the usual one for
// minutes, on phones with little memory above all.
static const QString kBroadcast = "am broadcast -f 0x10000000 -a org.chromium.chrome.browser.";

bool isInput(const QString &command)
{
    return command == "tap" || command == "swipe" || command == "type" || command == "tab"
           || command == "close_tab";
}

// Quotes text for the phone's shell. Without this, text from an API request
// could run any command on the phone.
QString quoted(QString text)
{
    return "'" + text.replace("'", "'\\''") + "'";
}

QString shellCommand(const QString &command, const Params &params, QString *error)
{
    auto fail = [error](const QString &message) {
        *error = message;
        return QString();
    };
    if (!kCommands.contains(command))
        return fail("unknown command, use " + kCommands.join(", "));

    QString cmd = kBroadcast + command.toUpper();
    const QString text = params.value("text");
    const bool usesText = command == "find" || command == "type"
                          || ((command == "tap" || command == "tab" || command == "close_tab") && !text.isEmpty());

    const QString element = params.value("element");
    if (!element.isEmpty() && (command == "find" || command == "tap")) {
        if (!isElementId(element))
            return fail("element must be an ID such as 1f0c9a3e");
        return cmd + " --es element " + element;
    }
    if (usesText) {
        if (text.isEmpty())
            return fail("text is required");
        if (text.size() > kMaxText)
            return fail(QString("text is longer than %1 characters").arg(kMaxText));
        for (const QChar c : text)
            if (c.category() == QChar::Other_Control)
                return fail("text must be a single line without control characters");
        cmd += " --es text " + quoted(text);
        if (command != "type" && params.contains("index")) {
            bool ok = false;
            const int index = params.value("index").toInt(&ok);
            if (!ok || index < 1)
                return fail("index must be 1 or more");
            cmd += QString(" --ei index %1").arg(index);
        }
    } else if (command == "tap" || command == "at") {
        bool okX = false, okY = false;
        const int x = params.value("x").toInt(&okX), y = params.value("y").toInt(&okY);
        if (!okX || !okY || x < 0 || y < 0)
            return fail(command == "tap" ? "text, element, or x and y in screen pixels, is required"
                                         : "x and y in screen pixels are required");
        cmd += QString(" --ei x %1 --ei y %2").arg(x).arg(y);
    } else if (command == "tab" || command == "close_tab") {
        const QString by = params.contains("id") ? "id" : "number";
        bool ok = false;
        const int value = params.value(by).toInt(&ok);
        if (!ok || value < (by == "id" ? 0 : 1))
            return fail("text, number (1 or more) or id is required");
        cmd += QString(" --ei %1 %2").arg(by).arg(value);
    } else if (command == "swipe") {
        const QString direction = params.value("direction").toLower();
        if (direction != "up" && direction != "down")
            return fail("direction must be up or down");
        cmd += " --es direction " + direction;
    } else if (command == "list") {
        const QString all = params.value("all").toLower();
        if (all == "1" || all == "true" || all == "yes")
            cmd += " --ez all true";
    }
    return cmd;
}

QString pointerCommand(QPoint from, QPoint to)
{
    if (from == to)
        return QString("input tap %1 %2").arg(from.x()).arg(from.y());
    return QString("input swipe %1 %2 %3 %4 300").arg(from.x()).arg(from.y()).arg(to.x()).arg(to.y());
}

QString keyCommand(const QString &key)
{
    return QString("input keyevent ") + (key == "home" ? "KEYCODE_HOME" : key == "wake" ? "KEYCODE_WAKEUP" : "KEYCODE_BACK");
}

bool isElementId(const QString &text)
{
    static const QRegularExpression rx("\\A[0-9a-f]{8}(?:-[1-9][0-9]{0,5})?\\z");
    return rx.match(text).hasMatch();
}

QString elementId(const QString &line)
{
    // Names are text from the page and can look like this too, but never at the end.
    static const QRegularExpression rx(" id ([0-9a-f]{8}(?:-\\d+)?)(?: \\(match \\d+ of \\d+\\))?$");
    return rx.match(line).captured(1);
}

Reply parseReply(const QString &output)
{
    Reply r;
    const qsizetype done = output.indexOf("Broadcast completed:");
    const qsizetype start = done < 0 ? -1 : output.indexOf(", data=\"", done);
    const qsizetype end = output.lastIndexOf('"');
    if (start < 0 || end < start + 8) {
        r.notReady = done >= 0;
        r.text = done >= 0 ? QStringLiteral("no answer from Chromium. Open it on the phone, and check that "
                                            "it is the build with touch commands")
                           : QStringLiteral("could not send the command: ") + output.trimmed().left(200);
        return r;
    }
    r.text = output.mid(start + 8, end - start - 8);
    if (r.text.startsWith("error: ")) {
        r.text = r.text.mid(7);
        r.notReady = r.text.startsWith("Chromium is ") || r.text.startsWith("the previous command")
                     || r.text.contains("not loaded") || r.text.startsWith("the Chromium window");
        return r;
    }
    r.ok = true;
    static const QRegularExpression time("^(?:tap at|swipe|typing) [^:\"]*: (\\d+) ms");
    r.inputMs = time.match(r.text).captured(1).toInt();
    return r;
}

QJsonArray parseElements(const QString &text)
{
    // 540,1647 link "All tools" area 50,1584 to 1030,1711 (980x127) (disabled) id 1f0c9a3e
    static const QString box = "-?\\d+,-?\\d+ to -?\\d+,-?\\d+ \\(\\d+x\\d+\\)";
    static const QRegularExpression lineRx(
        "^(-?\\d+),(-?\\d+) (.*) area (" + box + "(?: and " + box + ")*)(.*)$");
    static const QRegularExpression boxRx("(-?\\d+),(-?\\d+) to (-?\\d+),(-?\\d+)");
    static const QRegularExpression labelRx("^([^\"]+) \"(.*)\"$");

    QJsonArray elements;
    for (const QString &line : text.split('\n')) {
        const auto m = lineRx.match(line);
        if (!m.hasMatch())
            continue;
        QString kind = m.captured(3), name;
        const auto label = labelRx.match(kind);
        if (label.hasMatch()) {
            kind = label.captured(1);
            name = label.captured(2);
        } else if (kind.endsWith(" with no name")) {
            kind.chop(13);
        }
        QJsonArray areas;
        for (auto it = boxRx.globalMatch(m.captured(4)); it.hasNext();) {
            const auto b = it.next();
            areas.append(QJsonObject{{"left", b.captured(1).toInt()}, {"top", b.captured(2).toInt()},
                                     {"right", b.captured(3).toInt()}, {"bottom", b.captured(4).toInt()}});
        }

        // The states always come in this order. What covers an element is
        // text from the page, so don't search the whole rest for them.
        QString rest = m.captured(5);
        auto take = [&rest](const QString &flag) {
            if (!rest.startsWith(flag))
                return false;
            rest = rest.mid(flag.size());
            return true;
        };
        const bool selected = take(" (selected)");
        const bool disabled = take(" (disabled)");
        const QString state = rest.startsWith(" (covered")      ? "covered"
                              : rest.startsWith(" (hidden")     ? "hidden"
                              : rest.startsWith(" (off screen") ? "off screen"
                                                                : "visible";
        const QString id = elementId(line);
        elements.append(QJsonObject{{"x", m.captured(1).toInt()}, {"y", m.captured(2).toInt()},
                                    {"kind", kind},
                                    {"name", name.isEmpty() ? QJsonValue() : QJsonValue(name)},
                                    {"areas", areas}, {"selected", selected}, {"disabled", disabled},
                                    {"state", state}, {"id", id.isEmpty() ? QJsonValue() : QJsonValue(id)}, {"line", line}});
    }
    return elements;
}

Reply keepAwake(const QString &serial, int seconds)
{
    return run(serial, kBroadcast + QString("AWAKE --ei seconds %1").arg(seconds));
}

Reply run(const QString &serial, const QString &shellCommand)
{
    static const QRegularExpression working("^working (\\d+)$");
    QElapsedTimer timer;
    timer.start();
    QString command = shellCommand;
    while (true) {
        const Adb::Result r = Adb::shell(serial, command, kTimeoutMs);
        Reply reply;
        if (!r.started || r.timedOut) {
            reply.text = r.err;
            return reply;
        }
        reply = parseReply(r.out.isEmpty() ? r.err : r.out);
        const QString number = working.match(reply.text).captured(1);
        if (!reply.ok || number.isEmpty())
            return reply;
        if (timer.elapsed() > kGiveUpMs) {
            reply.ok = false;
            reply.text = "Chromium is still working on it";
            return reply;
        }
        command = kBroadcast + "WAIT --ei number " + number;
    }
}

} // namespace Touch
