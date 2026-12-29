#include "Loop.h"

#include "Sound.h"
#include "Touch.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>

const QStringList LoopStep::kTypes = {"open", "open_random", "tap", "tap_at", "tap_area", "tap_element", "swipe", "type", "key", "wait", "wait_page", "wait_text",
                                      "command", "sound", "set", "store_ip", "tab", "close_tab", "name_tab", "rerun", "loop",
                                      "wait_battery", "wait_captcha", "stop", "if", "else", "end_if"};
const QStringList LoopStep::kChecks = {"site", "not_site", "page", "not_page", "title", "text", "not_text", "element", "not_element",
                                       "front", "failed", "round", "time", "command", "variable", "battery", "captcha", "tab", "not_tab"};
const QStringList LoopStep::kSources = {"text", "add", "list", "command", "page"};
const QStringList LoopStep::kTabBy = {"text", "number", "id", "current"};
const QStringList LoopStep::kOnFail = {"stop", "retry", "skip"};

static constexpr int kMaxText = 500;     // see Touch.cpp
static constexpr int kMaxUrl = 4000;
static constexpr int kMaxPixels = 10000;
static constexpr int kMaxPause = 3600;

static QString secondsText(double s) { return QString::number(s) + (s == 1 ? " second" : " seconds"); }

QString LoopStep::siteOf(const QString &text)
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

QStringList LoopStep::addressList(const QString &text)
{
    static const QRegularExpression separator("[,;]*\\s+|[,;]+(?=https?://)",
                                              QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    static const QRegularExpression end("[,;]+$");
    return QString(text).trimmed().remove(end).split(separator, Qt::SkipEmptyParts);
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

int LoopStep::toPercent(const QString &text)
{
    static const QRegularExpression rx("^\\s*(\\d{1,3})\\s*%?\\s*$");
    const int n = rx.match(text).captured(1).toInt();
    return n <= 100 ? n : 0;
}

bool LoopStep::isWebsite(const QString &url)
{
    return url.startsWith("https://", Qt::CaseInsensitive) || url.startsWith("http://", Qt::CaseInsensitive);
}

QString LoopStep::describe(bool showTyped) const
{
    const QString own = type == "else" || type == "end_if" ? QString() : label.trimmed();
    return own.isEmpty() ? defaultName(showTyped) : own;
}

QString LoopStep::defaultName(bool showTyped) const
{
    const QString q = '"' + (text.size() > 60 ? text.left(60) + "…" : text) + '"';
    const QString as = tabId.trimmed().isEmpty() ? QString() : " in the tab \"" + tabId.trimmed() + '"';
    if (type == "open")
        return "Open " + (text.size() > 60 ? text.left(60) + "…" : text) + as;
    if (type == "open_random") {
        const qsizetype n = addressList(text).size();
        return (n == 1 ? "Open " + q.mid(1, q.size() - 2) : QString("Open one of %1 addresses at random").arg(n)) + as;
    }
    if (type == "tap")
        return "Tap " + q + (index > 1 ? QString(" (match %1)").arg(index) : QString());
    if (type == "tap_at")
        return QString("Tap at %1, %2").arg(x).arg(y);
    if (type == "tap_element")
        return "Tap the " + (element.isEmpty() ? QString("element") : element) + (id.isEmpty() ? QString() : " with ID " + id);
    if (type == "tap_area")
        return QString("Tap anywhere in %1 at %2, %3 (%4x%5)").arg(element.isEmpty() ? QString("the area") : "the " + element)
            .arg(x).arg(y).arg(width).arg(height);
    if (type == "swipe")
        return "Swipe " + direction + (count > 1 ? QString(" %1 times").arg(count) : QString());
    if (type == "set") {
        const QString n = name.isEmpty() ? QString("a variable") : name;
        if (from == "add")
            return "Add " + text + " to " + n;
        if (from == "list")
            return "Set " + n + (showTyped ? " to the next of " + q : QString(" to the next of a list"));
        if (from == "page")
            return "Set " + n + " to what the page shows after " + q;
        if (from == "command")
            return "Set " + n + (showTyped ? " to the output of " + q : QString(" to the output of a command"));
        return "Set " + n + (showTyped ? " to " + q : QString());
    }
    if (type == "type" && !showTyped && !variables().isEmpty())
        return "Type text with variables";
    if (type == "type")
        return showTyped ? "Type " + q : QString("Type %1 character%2").arg(text.size()).arg(text.size() == 1 ? "" : "s");
    if (type == "command")
        return showTyped ? "Run " + q : QString("Run a command on this computer");
    if (type == "sound")
        return "Play " + Sound::name(text) + (count > 1 ? QString(" %1 times").arg(count) : QString());
    if (type == "key")
        return key == "enter" ? "Press Enter" : "Press Back";
    if (type == "rerun")
        return count == 1 ? QString("Rerun the loop, once") : QString("Rerun the loop, up to %1 times").arg(count);
    if (type == "loop")
        return text.isEmpty() ? QString("Run another loop") : "Run the loop " + q;
    if (isOpenTab())
        return "Close the open tab";
    if (isTab() && isTabNumber())
        return QString(type == "tab" ? "Switch to tab %1" : "Close tab %1").arg(index);
    if (type == "name_tab")
        return "Give the open tab the ID " + q;
    if (isTabId())
        return (type == "tab" ? "Switch to the tab with ID " : "Close the tab with ID ") + q;
    if (isTab())
        return (type == "tab" ? "Switch to the tab with " : "Close the tab with ") + q + (index > 1 ? QString(" (match %1)").arg(index) : QString());
    if (type == "stop")
        return "Stop the loop";
    if (type == "wait_battery")
        return "Wait until the battery has " + QString(text).remove('%').trimmed() + "%";
    if (type == "wait_captcha")
        return "Wait for a person at a CAPTCHA";
    if (type == "store_ip")
        return "Store the public IP";
    if (type == "wait")
        return "Wait " + secondsText(seconds);
    if (type == "wait_page")
        return "Wait for an address with " + q;
    if (type == "wait_text")
        return "Wait for " + q;
    if (type == "if") {
        if (check == "front")
            return "If Chromium is in front";
        if (check == "captcha")
            return "If a CAPTCHA appears";
        if (check == "failed")
            return "If the step before failed";
        if (checksTab())
            return "If " + (from == "id" ? "the tab with ID " + q : from == "number" ? QString("tab %1").arg(index) : "a tab with " + q)
                   + (check == "tab" ? " is open" : " is not open");
        if (check == "round")
            return "If the round is " + text;
        if (check == "battery")
            return "If the battery is below " + QString(text).remove('%').trimmed() + "%";
        if (check == "time")
            return "If the time is " + text;
        if (check == "variable") {
            static const QHash<QString, QString> how = {
                {"is", " is equal to "}, {"not", " is not equal to "}, {"less", " is less than "}, {"more", " is more than "},
                {"most", " is at most "}, {"least", " is at least "}, {"has", " has "},          {"not_has", " doesn't have "},
            };
            return "If " + (name.isEmpty() ? QString("a variable") : name) + how.value(compare, " ? ") + q;
        }
        if (isById())
            return "If the " + (element.isEmpty() ? QString("element") : element) + (id.isEmpty() ? QString() : " with ID " + id)
                   + (check == "element" ? " is on the page" : " isn't on the page");
        if (check == "command")
            return showTyped ? "If this succeeds: " + q.mid(1, q.size() - 2) : QString("If a command succeeds");
        static const QHash<QString, QString> words = {
            {"site", "If the site is "},          {"not_site", "If the site is not in "},
            {"page", "If the address has "},      {"not_page", "If the address doesn't have "},
            {"title", "If the title has "},       {"text", "If the page shows "},
            {"not_text", "If the page doesn't show "},
        };
        if (check == "site" && siteList(text).size() > 1)
            return "If the site is in " + q;
        return words.value(check, "If ") + q;
    }
    if (type == "else")
        return "Else";
    if (type == "end_if")
        return "End if";
    return "Unknown step " + type;
}

QStringList LoopStep::variables() const
{
    return isCommand() || type == "sound" || type == "loop" || isTabNumber() || isOpenTab() ? QStringList()
           : type.startsWith("open") ? Variables::used(text + ' ' + tabId) : Variables::used(text);
}

LoopStep LoopStep::expanded(const Variables::Map &values, int round) const
{
    LoopStep s = *this;
    if (isCommand() || type == "sound" || type == "loop")
        return s;
    if (type == "set" && from == "list") {
        const QStringList items = text.split(',');
        s.text = items[(qMax(1, round) - 1) % items.size()].trimmed();
    }
    if (type == "open_random") {
        const QStringList items = addressList(text);
        s.text = items.isEmpty() ? QString() : items[QRandomGenerator::global()->bounded(items.size())];
    }
    s.text = type.startsWith("open") ? Variables::expandUrl(s.text, values) : Variables::expand(s.text, values);
    s.tabId = Variables::expand(tabId, values);
    return s;
}

QString LoopStep::problem(bool isExpanded) const
{
    const bool open = !isExpanded && !variables().isEmpty();  // what the text will be isn't known yet
    if (!kTypes.contains(type))
        return "unknown type \"" + type + "\"";
    if (!kOnFail.contains(onFail))
        return "on_fail must be stop, retry or skip";
    if (label.size() > kMaxLabel)
        return QString("the name is longer than %1 characters").arg(kMaxLabel);
    for (const QChar c : label)
        if (c.category() == QChar::Other_Control)
            return "the name must be a single line";
    if (type == "open" || type == "open_random") {
        if (tabId.size() > kMaxTabId)
            return QString("the tab ID is longer than %1 characters").arg(kMaxTabId);
        for (const QChar c : tabId)
            if (c.category() == QChar::Other_Control)
                return "the tab ID must be a single line";
        if (text.size() > kMaxUrl)
            return QString("the text is longer than %1 characters").arg(kMaxUrl);
        const QStringList addresses = type == "open" || isExpanded ? QStringList{text} : addressList(text);
        if (addresses.isEmpty())
            return "the list of addresses is empty";
        for (const QString &address : addresses) {
            QString t = address;
            if (open) {  // check the parts that are known
                static const QRegularExpression first("^\\{[A-Za-z]");
                Variables::Map any;
                for (const QString &v : variables())
                    any[v] = "1";
                t = first.match(address).hasMatch() ? QString("https://x") : Variables::expandUrl(address, any);
            }
            const QUrl url(t, QUrl::StrictMode);
            if (!url.isValid() || url.host().isEmpty() || (url.scheme() != "https" && url.scheme() != "http"))
                return addresses.size() == 1 ? QString("the address must start with https:// or http://")
                                             : "\"" + address.left(60) + "\" must start with https:// or http://";
        }
    }
    if (type == "tap" || type == "type" || type == "wait_page" || type == "wait_text"
        || (type == "if" && checkHasText()) || type == "command" || type == "set" || type == "wait_battery"
        || isTabText() || type == "name_tab") {
        const bool mayBeEmpty = (type == "if" && check == "variable") || (type == "set" && from == "text")
                                || (type == "set" && from == "list" && isExpanded);
        if (mayBeEmpty)
            ;
        else if (type == "type" ? text.isEmpty() : text.trimmed().isEmpty())
            return "the text is empty";
        const int most = isCommand() || type == "set" || (type == "if" && (check.endsWith("site") || check == "variable")) ? kMaxUrl : kMaxText;
        if (text.size() > most)
            return QString("the text is longer than %1 characters").arg(most);
        for (const QChar c : text)
            if (c.category() == QChar::Other_Control)
                return "the text must be a single line";
    }
    if (type == "if" && !kChecks.contains(check))
        return "check must be one of " + kChecks.join(", ");
    if (type == "set" || (type == "if" && check == "variable")) {
        const bool given = type == "if" && Variables::builtIn().contains(name.toLower());
        const QString p = given ? QString() : Variables::nameProblem(name);
        if (!p.isEmpty())
            return p;
    }
    if (type == "set" && !kSources.contains(from))
        return "from must be one of " + kSources.join(", ");
    if (type == "if" && check == "variable" && !Variables::comparisons().contains(compare))
        return "compare must be one of " + Variables::comparisons().join(", ");
    double number = 0;
    if (!open && type == "set" && from == "add" && !Variables::toNumber(text, &number))
        return "\"" + text.left(60) + "\" is not a number";
    bool valid = true;
    if (!open && type == "if" && check == "round" && (isRound(1, text, &valid), !valid))
        return "the round must look like 1, 4-6 or every 10";
    if (!open && (type == "wait_battery" || (type == "if" && check == "battery")) && toPercent(text) == 0)
        return "the battery level must be 1 to 100";
    if (!open && type == "if" && check == "time" && (isTime({}, text, &valid), !valid))
        return "the time must look like 09:00-17:30";
    if (!open && type == "if" && check.endsWith("site")) {
        const QStringList sites = siteList(text);
        if (sites.isEmpty())
            return "the list of sites is empty";
        for (const QString &site : sites)
            if (siteOf(site).isEmpty())
                return "\"" + site.left(60) + "\" does not look like example.com";
    }
    if (hasTabId() && text.trimmed().size() > kMaxTabId)
        return QString("the tab ID is longer than %1 characters").arg(kMaxTabId);
    if ((isTab() || checksTab()) && !kTabBy.contains(from))
        return "from must be one of " + kTabBy.join(", ");
    if (type == "tab" && from == "current")
        return "the open tab is already shown, choose another one";
    if (checksTab() && from == "current")
        return "from must be text, number or id";
    if ((type == "tap" || isTab() || isTabNumber()) && (index < 1 || index > 1000))
        return "the match or number must be 1 to 1000";
    if (isById() && id.isEmpty())
        return "choose the element on the screen";
    if (isById() && (!Touch::isElementId(id) || element.size() > 200))
        return "the ID is wrong, it should look like 1f0c9a3e";
    if (type == "tap_area" && (width < 1 || height < 1))
        return "choose the area on the screen";
    if (type == "tap_area" && (width > kMaxPixels || height > kMaxPixels || x > kMaxPixels || y > kMaxPixels || element.size() > 40))
        return "the area is too big";
    if ((type == "tap_at" || type == "tap_area") && (x < 0 || y < 0))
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
    if (type == "loop" && text.trimmed().isEmpty())
        return "choose the loop to run";
    if (type == "rerun" && (count < 1 || count > Loop::kMaxRounds))
        return QString("the number of reruns must be 1 to %1").arg(Loop::kMaxRounds);
    if (type == "swipe" && (count < 1 || count > 100))
        return "the number of swipes must be 1 to 100";
    if (type == "key" && key != "back" && key != "enter")
        return "the key must be back or enter";
    if ((type == "wait" || type.startsWith("open") || type == "tab" || type == "if" || isCommand() || isRead() || type.startsWith("wait_")) && !(seconds >= 0 && seconds <= maxSeconds()))
        return QString("the time must be 0 to %1 seconds").arg(maxSeconds());
    return {};
}

QJsonObject LoopStep::toJson() const
{
    QJsonObject o{{"type", type}};
    if (type.startsWith("open") || type == "tap" || type == "type" || type == "wait_page" || type == "wait_text"
        || (type == "if" && checkHasText()) || type == "command" || type == "sound" || type == "set" || type == "loop" || type == "wait_battery"
        || isTabText() || type == "name_tab")
        o["text"] = text;
    if (type.startsWith("open") && !tabId.trimmed().isEmpty())
        o["tab_id"] = tabId.trimmed();
    if (type == "if")
        o["check"] = check;
    if (type == "set" || (type == "if" && check == "variable"))
        o["name"] = name;
    if (type == "set" || isTab() || checksTab())
        o["from"] = from;
    if (type == "if" && check == "variable")
        o["compare"] = compare;
    if ((type == "tap" && index != 1) || (isTab() && !isOpenTab() && !isTabId()) || isTabNumber())
        o["index"] = index;
    if (type == "tap_at" || type == "tap_area") {
        o["x"] = x;
        o["y"] = y;
    }
    if (isById()) {
        o["id"] = id;
        if (!element.isEmpty())
            o["element"] = element;
    }
    if (type == "tap_area") {
        o["width"] = width;
        o["height"] = height;
        if (!element.isEmpty())
            o["element"] = element;
    }
    if (type == "swipe") {
        o["direction"] = direction;
        o["count"] = count;
    }
    if (type == "sound" || type == "rerun")
        o["count"] = count;
    if (type == "key")
        o["key"] = key;
    if (type == "wait" || type.startsWith("open") || type == "tab" || (type == "if" && checkWaits()) || isCommand() || isRead()
        || type.startsWith("wait_"))
        o["seconds"] = seconds;
    if (onFail != "stop" && !isBlock())
        o["on_fail"] = onFail;
    if (!label.trimmed().isEmpty())
        o["label"] = label.trimmed();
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
    s.width = o.value("width").toInt();
    s.height = o.value("height").toInt();
    s.element = o.value("element").toString();
    s.id = o.value("id").toString();
    s.direction = o.value("direction").toString("up");
    s.count = o.value("count").toInt(1);
    s.key = o.value("key").toString("back");
    s.seconds = o.value("seconds").toDouble(s.type == "wait" ? 1 : s.type == "if" ? 5 : s.type == "command" ? 30 : 20);
    s.check = o.value("check").toString("site");
    s.name = o.value("name").toString();
    s.from = o.value("from").toString(s.checksTab() ? "id" : "text");  // an if tab was always about an id before
    s.compare = o.value("compare").toString("is");
    if (s.type == "set" && !o.contains("seconds"))
        s.seconds = 30;
    s.onFail = o.value("on_fail").toString("stop");
    s.tabId = o.value("tab_id").toString();
    s.label = o.value("label").toString();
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

QPair<int, int> Loop::span(int row) const
{
    const QList<int> parts = blocks()[row].parts;
    if (parts.size() < 2)
        return {row, 1};
    return {parts.first(), parts.last() - parts.first() + 1};
}

QStringList Loop::variables() const
{
    QStringList names;
    for (const LoopStep &s : steps)
        if (s.type == "set" && !names.contains(s.name.toLower()))
            names << s.name.toLower();
    return names;
}

QString Loop::unknownVariable(int step, const QStringList &known) const
{
    const LoopStep &s = steps[step];
    const QStringList names = variables() + known + Variables::builtIn();
    for (const QString &v : s.variables())
        if (!names.contains(v))
            return QString("no step sets the variable \"%1\". For the text itself, write {{%1}}").arg(v);
    if (s.type == "if" && s.check == "variable" && !names.contains(s.name.toLower()))
        return "no step sets the variable \"" + s.name + "\"";
    return {};
}

QString Loop::stepsProblem() const
{
    if (steps.isEmpty())
        return "the loop has no steps";
    if (steps.size() > kMaxSteps)
        return QString("the loop has more than %1 steps").arg(kMaxSteps);
    if (rounds < 0 || rounds > kMaxRounds)
        return QString("rounds must be 0 to %1").arg(kMaxRounds);
    if (!(pause >= 0 && pause <= kMaxPause))
        return QString("the pause must be 0 to %1 seconds").arg(kMaxPause);
    if (popups.size() > kMaxPopups)
        return QString("the loop closes more than %1 pop-ups").arg(kMaxPopups);
    for (const QString &p : popups) {
        if (p.trimmed().isEmpty() || p.size() > kMaxPopupText)
            return QString("the button of a pop-up must have 1 to %1 characters").arg(kMaxPopupText);
        for (const QChar c : p)
            if (c.category() == QChar::Other_Control)
                return "the button of a pop-up must be a single line";
    }
    const QList<Block> nested = blocks();
    for (int i = 0; i < steps.size(); ++i) {
        const QString p = steps[i].problem().isEmpty() ? nested[i].problem : steps[i].problem();
        if (!p.isEmpty())
            return QString("step %1: %2").arg(i + 1).arg(p);
    }
    return {};
}

QString Loop::problem(const QStringList &known) const
{
    const QString p = stepsProblem();
    if (!p.isEmpty())
        return p;
    for (int i = 0; i < steps.size(); ++i) {
        const QString p = unknownVariable(i, known);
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
    QJsonObject o{{"name", name}, {"rounds", rounds}, {"pause", pause}, {"steps", a}};
    if (!popups.isEmpty())
        o["popups"] = QJsonArray::fromStringList(popups);
    return o;
}

Loop Loop::fromJson(const QJsonObject &o)
{
    Loop l;
    l.name = o.value("name").toString();
    l.rounds = o.value("rounds").toInt(1);
    l.pause = o.value("pause").toDouble(2);
    for (const auto &v : o.value("steps").toArray())
        l.steps << LoopStep::fromJson(v.toObject());
    for (const auto &v : o.value("popups").toArray())
        l.popups << v.toString();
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

QString collect(const QString &name, const QStringList &by, QMap<QString, Loop> *loops)
{
    if (!by.isEmpty() && by.last() == name)
        return "a loop can't run itself. Use \"Rerun the loop\" for that";
    if (by.contains(name))
        return "the loops would run each other without end: " + (by.mid(by.indexOf(name)) + QStringList{name}).join(" > ");
    if (loops->contains(name))
        return {};
    if (by.size() > 10)
        return "too many loops run one another";
    Loop loop;
    QString error;
    if (!load(name, &loop, &error))
        return error;
    if (loop.rounds == 0)
        return "the loop \"" + name + "\" runs until it is stopped, so this one would never go on. Give it a number of rounds";
    for (int i = 0; i < loop.steps.size(); ++i) {
        if (loop.steps[i].type != "loop" || loop.steps[i].text.isEmpty())
            continue;
        error = collect(loop.steps[i].text, by + QStringList{name}, loops);
        if (!error.isEmpty())
            return QString("in the loop \"%1\", step %2: %3").arg(name).arg(i + 1).arg(error);
    }
    loops->insert(name, loop);
    return {};
}

QStringList variables(const Loop &loop, const QMap<QString, Loop> &others)
{
    QStringList names = loop.variables();
    for (const Loop &other : others)
        names += other.variables();
    names.removeDuplicates();
    return names;
}

QString problem(const Loop &loop, const QStringList &known, QMap<QString, Loop> *others)
{
    QMap<QString, Loop> found;
    QString p = loop.stepsProblem();
    for (int i = 0; p.isEmpty() && i < loop.steps.size(); ++i) {
        if (loop.steps[i].type != "loop")
            continue;
        p = collect(loop.steps[i].text, {loop.name}, &found);
        if (!p.isEmpty())
            p = QString("step %1: %2").arg(i + 1).arg(p);
    }
    const QStringList all = known + variables(loop, found);
    if (p.isEmpty())
        p = loop.problem(all);
    for (auto it = found.begin(); p.isEmpty() && it != found.end(); ++it) {
        p = it->problem(all);
        if (!p.isEmpty())
            p = "in the loop \"" + it.key() + "\", " + p;
    }
    if (others)
        *others = found;
    return p;
}

static constexpr const char *kFileKey = "ant_manager_loops";

QByteArray toFile(const QStringList &names, QString *error)
{
    QStringList todo = names, done;
    QJsonArray loops;
    while (!todo.isEmpty()) {
        const QString name = todo.takeFirst();
        if (done.contains(name))
            continue;
        done << name;
        Loop loop;
        if (!load(name, &loop, error)) {
            if (names.contains(name))
                return {};
            continue;  // a step runs a loop that is missing here too
        }
        loops.append(loop.toJson());
        for (const LoopStep &s : std::as_const(loop.steps))
            if (s.type == "loop" && !s.text.isEmpty())
                todo << s.text;
    }
    error->clear();
    return QJsonDocument(QJsonObject{{kFileKey, 1}, {"loops", loops}}).toJson();
}

static QString freeName(const QString &name, const QStringList &taken)
{
    for (int i = 2;; ++i) {
        const QString end = QString(" (%1)").arg(i), other = name.left(60 - end.size()).trimmed() + end;
        if (!taken.contains(other, Qt::CaseInsensitive))
            return other;
    }
}

bool fromFile(const QByteArray &data, Imported *result, QString *error)
{
    *result = {};
    QJsonParseError e;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &e);
    const QJsonObject o = doc.object();
    QJsonArray list = o.value("loops").toArray();
    if (o.value("steps").isArray())
        list = {o};
    if (list.isEmpty()) {
        *error = e.error != QJsonParseError::NoError ? "it is damaged, or not a file with loops: " + e.errorString()
                                                     : QString("there are no loops in it");
        return false;
    }
    QList<Loop> loops;
    QStringList inFile;
    for (const QJsonValue &v : std::as_const(list)) {
        const Loop loop = Loop::fromJson(v.toObject());
        *error = nameProblem(loop.name);
        if (error->isEmpty() && inFile.contains(loop.name, Qt::CaseInsensitive))
            *error = "it is in the file twice";
        if (error->isEmpty())
            *error = loop.stepsProblem();
        if (!error->isEmpty()) {
            *error = "the loop \"" + loop.name.left(60) + "\" can't be used: " + *error;
            return false;
        }
        inFile << loop.name;
        loops << loop;
    }
    const QStringList before = names();
    QStringList taken = before + inFile;
    QList<Loop> added;
    for (Loop &loop : loops) {
        Loop there;
        QString ignored;
        if (before.contains(loop.name) && load(loop.name, &there, &ignored) && there.toJson() == loop.toJson()) {
            result->same << loop.name;
            continue;
        }
        if (before.contains(loop.name, Qt::CaseInsensitive)) {
            const QString name = freeName(loop.name, taken);
            taken << name;
            result->renamed[loop.name] = name;
            loop.name = name;
        }
        added << loop;
    }
    for (Loop &loop : added) {
        for (LoopStep &s : loop.steps) {
            if (s.type == "loop")
                s.text = result->renamed.value(s.text, s.text);
            result->commands += s.isCommand();
        }
        if (!save(loop, error)) {
            for (const QString &name : std::as_const(result->added))
                remove(name);
            *result = {};
            return false;
        }
        result->added << loop.name;
    }
    return true;
}

QStringList runBy(const QString &name)
{
    QStringList list;
    for (const QString &other : names()) {
        Loop loop;
        QString error;
        if (!load(other, &loop, &error))
            continue;
        for (const LoopStep &s : std::as_const(loop.steps))
            if (s.type == "loop" && s.text == name && !list.contains(other))
                list << other;
    }
    return list;
}

} // namespace LoopStore
