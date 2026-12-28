#pragma once

#include <QHash>
#include <QJsonArray>
#include <QPoint>
#include <QString>
#include <QStringList>

// Touch commands for the Chromium build whose ModelSwipeInjector answers adb
// broadcasts. No state and no I/O except in run(), which blocks.
namespace Touch {

using Params = QHash<QString, QString>;

extern const QStringList kCommands; // list, find, at, tap, swipe, type, tabs, tab, close_tab

// Commands that change something on the phone, rather than only reading it.
bool isInput(const QString &command);

// Builds the phone's shell command. Returns an empty string and sets *error if
// the parameters are not usable.
QString shellCommand(const QString &command, const Params &params, QString *error);

// Android's own input, for what is not Chromium. from == to: a tap.
QString pointerCommand(QPoint from, QPoint to);
QString keyCommand(const QString &key);  // back, home or wake

struct Reply {
    bool ok = false;
    bool notReady = false; // Chromium is closed, in the background or busy
    QString text;          // Chromium's answer, or what went wrong
    int inputMs = 0;       // how long the phone goes on tapping, swiping or typing
};

// Extracts Chromium's answer from the output of `am broadcast`.
Reply parseReply(const QString &output);

// Turns the answer to list or find into one object per element.
QJsonArray parseElements(const QString &text);

// The id of an element is at the end of its line. Empty if it has none.
QString elementId(const QString &line);
bool isElementId(const QString &text);

// Quotes text for the phone's shell.
QString quoted(QString text);

// Asks Chromium to keep the screen on for this long from now. 0 = no longer.
// It does so also while another command is in progress.
Reply keepAwake(const QString &serial, int seconds);

Reply run(const QString &serial, const QString &shellCommand);

} // namespace Touch
