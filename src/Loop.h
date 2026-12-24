#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QTime>

// One instruction of a loop. Only the fields that its type uses matter.
struct LoopStep {
    // open, tap, tap_at, swipe, type, key, wait, wait_page, wait_text, command, sound, if, else, end_if
    static const QStringList kTypes;
    // site, not_site, page, not_page, title, text, not_text, front, failed, round, time, command
    static const QStringList kChecks;
    static const QStringList kOnFail;  // stop, retry, skip

    QString type = "tap";
    QString text;             // address, name, typed text, what to wait for, or a sound
    int index = 1;            // tap: which of several matches
    int x = 0, y = 0;         // tap_at
    QString direction = "up"; // swipe
    int count = 1;            // swipe, sound
    QString key = "back";     // key: back or enter
    double seconds = 20;      // wait: how long. open, wait_page, wait_text, command, if: time limit
    QString check = "site";   // if: what to check, one of kChecks
    QString onFail = "stop";

    // if, else, end_if: they decide which of the other steps run.
    bool isBlock() const { return type == "if" || type == "else" || type == "end_if"; }
    // Whether the address belongs to one of the sites, or to a part of one such
    // as m.example.com. The sites are separated by commas or spaces.
    static bool isSite(const QString &url, const QString &sites);
    static bool isWebsite(const QString &url);
    // Whether text such as "1, 4-6, every 10" includes the round.
    static bool isRound(int round, const QString &text, bool *valid = nullptr);
    // Whether the time is in text such as "09:00-17:30" or "22:00-06:00".
    static bool isTime(const QTime &time, const QString &text, bool *valid = nullptr);
    // What an if has: some checks have no text, or an answer without waiting.
    bool checkHasText() const { return check != "front" && check != "failed"; }
    bool checkWaits() const { return check != "failed" && check != "round" && check != "time"; }
    // For people. Typed text and commands are only included if showTyped is set,
    // as they can be private.
    QString describe(bool showTyped = false) const;
    // Empty if the step can be run, or what is wrong with it.
    QString problem() const;
    QJsonObject toJson() const;
    static LoopStep fromJson(const QJsonObject &o);
};

struct Loop {
    static constexpr int kMaxSteps = 200, kMaxRounds = 100000;

    QString name;
    int rounds = 1;           // 0 = until stopped
    double pause = 2;         // seconds between rounds
    QList<LoopStep> steps;

    // How the steps are nested by if, else and end_if.
    struct Block {
        int depth = 0;        // for indenting
        int next = -1;        // if: where to go when it isn't true. else: its end_if
        QList<int> parts;     // if, else, end_if: the rows of the whole block
        QString problem;
    };
    QList<Block> blocks() const;

    QString problem() const;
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
} // namespace LoopStore
