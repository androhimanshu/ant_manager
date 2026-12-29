#pragma once

#include "Variables.h"

#include <QJsonObject>
#include <QList>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QTime>

// One instruction of a loop. Only the fields that its type uses matter.
struct LoopStep {
    // open, tap, tap_at, tap_area, tap_element, swipe, type, key, wait, wait_page, wait_text, command, sound, set, store_ip, tab, rerun, loop,
    // wait_battery, wait_captcha, stop, if, else, end_if, name_tab (gives the open tab an id)
    static const QStringList kTypes;
    // site, not_site, page, not_page, title, text, not_text, element, not_element, front, failed, round, time, command,
    // variable, battery, captcha, tab, not_tab: whether the tab that from describes is open
    static const QStringList kChecks;
    // text, add, list, command, page: where set gets the value from
    static const QStringList kSources;
    static const QStringList kTabBy;  // text, number, id, current: how tab, close_tab and if tab find the tab. id: see tabId. current: only close_tab
    static const QStringList kOnFail;  // stop, retry, skip

    QString type = "tap";
    QString text;             // address, name, typed text, what to wait for, a sound, a value, or the loop to run
    int index = 1;            // tap, tab, close_tab: which of several matches. These and if tab: or the number of the tab
    int x = 0, y = 0;         // tap_at. tap_area: its left top corner
    int width = 0, height = 0;  // tap_area
    QString element;          // tap_area: the kind of element that has to be there, such as button. Empty = any.
                              // tap_element, if element: what it was when it was chosen, for people
    QString id;               // tap_element, if element: the id that Chromium gives it
    QString direction = "up"; // swipe
    int count = 1;            // swipe, sound. rerun: at most how often in a run
    QString key = "back";     // key: back or enter
    double seconds = 20;      // wait: how long. open, wait_page, wait_text, command, if: time limit
    QString check = "site";   // if: what to check, one of kChecks
    QString name;             // set, if variable: the name of the variable
    QString from = "text";    // set: one of kSources. tab, close_tab, if tab: one of kTabBy
    QString compare = "is";   // if variable: one of Variables::comparisons()
    QString onFail = "stop";
    QString tabId;            // open, open_random: people's own name for the tab, which then is one of its own. Can be empty
    QString label;            // a name of its own for people. Empty = defaultName()
    static constexpr int kMaxLabel = 60, kMaxTabId = 60;

    // if, else, end_if: they decide which of the other steps run.
    bool isBlock() const { return type == "if" || type == "else" || type == "end_if"; }
    // Whether the address belongs to one of the sites, or to a part of one such
    // as m.example.com. The sites are separated by commas or spaces.
    static bool isSite(const QString &url, const QString &sites);
    static bool isWebsite(const QString &url);
    static QString siteOf(const QString &url);  // "https://www.Example.com/a" -> "example.com". Empty if it isn't a site
    // open_random: separated by spaces, or commas in front of the next one, as addresses can have commas.
    static QStringList addressList(const QString &text);
    // Whether text such as "1, 4-6, every 10" includes the round.
    static bool isRound(int round, const QString &text, bool *valid = nullptr);
    // Whether the time is in text such as "09:00-17:30" or "22:00-06:00".
    static bool isTime(const QTime &time, const QString &text, bool *valid = nullptr);
    // What an if has: some checks have no text, or an answer without waiting.
    bool checkHasText() const { return check != "front" && check != "failed" && check != "captcha" && !check.endsWith("element") && !(checksTab() && from == "number"); }
    bool checkWaits() const { return check != "failed" && check != "round" && check != "time" && check != "variable" && check != "battery" && !check.endsWith("tab"); }
    // set: reads its value from the page. The text is what is in front of it there.
    bool isRead() const { return type == "set" && from == "page"; }
    // Is about the element with an id.
    bool isById() const { return type == "tap_element" || (type == "if" && check.endsWith("element")); }
    // An if that looks for something on the page itself, not only its address or title.
    bool looksAtPage() const { return type == "if" && (check.endsWith("text") || check.endsWith("element")); }
    // The longest time limit that makes sense for this step.
    int maxSeconds() const { return type == "wait_battery" ? 6 * 3600 : 3600; }
    // Of a battery, such as "20" or "20%". 0 if it isn't 1 to 100.
    static int toPercent(const QString &text);
    // Commands get variables from their environment instead of in their text, which
    // could then contain other commands.
    bool isTab() const { return type == "tab" || type == "close_tab"; }
    bool checksTab() const { return type == "if" && check.endsWith("tab"); }
    bool isTabNumber() const { return (isTab() || checksTab()) && from == "number"; }
    bool isOpenTab() const { return type == "close_tab" && from == "current"; }  // the one that is shown
    bool isTabId() const { return isTab() && from == "id"; }
    // The text is the id of a tab.
    bool hasTabId() const { return isTabId() || type == "name_tab" || (checksTab() && from == "id"); }
    bool isTabText() const { return isTab() && !isTabNumber() && !isOpenTab(); }  // or an id
    bool isCommand() const
    {
        return type == "command" || (type == "if" && check == "command") || (type == "set" && from == "command");
    }
    QRect area() const { return {x, y, width, height}; }
    // The variables in its text.
    QStringList variables() const;
    // The step with their values in its text, for running it.
    LoopStep expanded(const Variables::Map &values, int round) const;
    // For people. Typed text and commands are only included if showTyped is set,
    // as they can be private.
    QString describe(bool showTyped = false) const;  // the name that people gave it, or else:
    QString defaultName(bool showTyped = false) const;
    // Empty if the step can be run, or what is wrong with it.
    // Texts with variables are only checked fully once they are expanded.
    QString problem(bool isExpanded = false) const;
    QJsonObject toJson() const;
    static LoopStep fromJson(const QJsonObject &o);
};

struct Loop {
    // The rows that belong to the step: from an If to its End if, or just the one.
    QPair<int, int> span(int row) const;  // first, count

    static constexpr int kMaxSteps = 200, kMaxRounds = 100000;

    QString name;
    int rounds = 1;           // 0 = until stopped
    double pause = 2;         // seconds between rounds
    QList<LoopStep> steps;
    // Names of buttons, such as "No thanks", that are tapped whenever they show up.
    QStringList popups;
    static constexpr int kMaxPopups = 10, kMaxPopupText = 80;  // Chromium cuts longer names

    // How the steps are nested by if, else and end_if.
    struct Block {
        int depth = 0;        // for indenting
        int next = -1;        // if: where to go when it isn't true. else: its end_if
        QList<int> parts;     // if, else, end_if: the rows of the whole block
        QString problem;
    };
    QList<Block> blocks() const;

    QStringList variables() const;  // the names that its steps set, in lower case
    // What is wrong if the step uses a variable that no step sets.
    QString unknownVariable(int step, const QStringList &known = {}) const;
    // Without looking at the variables, or at the loops that this one runs: see LoopStore::problem().
    QString stepsProblem() const;
    // known: variables that have a value although no step sets them.
    QString problem(const QStringList &known = {}) const;
    QJsonObject toJson() const;
    static Loop fromJson(const QJsonObject &o);
};

// Loops are files in ~/.config/ant_manager/loops, one JSON object each.
namespace LoopStore {
QString directory();
QString nameProblem(const QString &name);
QStringList names();
bool load(const QString &name, Loop *loop, QString *error);
bool save(const Loop &loop, QString *error);
bool remove(const QString &name);

// Loops can run others, which can run others too. They share their variables.
// Adds the loop, and those that it runs, to loops. by: the loops that run it, the
// first one first. Returns what is wrong: one is missing, never ends or runs itself.
QString collect(const QString &name, const QStringList &by, QMap<QString, Loop> *loops);
// The variables that the loop and the others set.
QStringList variables(const Loop &loop, const QMap<QString, Loop> &others);
// Like Loop::problem(), but also checks the loops that it runs, and returns them in others.
QString problem(const Loop &loop, const QStringList &known = {}, QMap<QString, Loop> *others = nullptr);
// Loops as a file for another computer, with the loops that they run.
QByteArray toFile(const QStringList &names, QString *error);
struct Imported {
    QStringList added, same;          // same: they were there already
    QMap<QString, QString> renamed;   // from -> to, as another loop has the name
    int commands = 0;                 // steps that run commands on this computer
};
// Adds the loops of such a file, or of one from directory(). Never replaces a loop.
// Adds all of them or, if something is wrong, none.
bool fromFile(const QByteArray &data, Imported *result, QString *error);
QStringList runBy(const QString &name);  // the loops with a step that runs this one
} // namespace LoopStore
