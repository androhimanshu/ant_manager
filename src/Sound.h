#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// Sounds played through pw-play / paplay / aplay. A sound is the id of a
// built-in one, "none", or the full path of an audio file.
namespace Sound {

struct BuiltIn {
    const char *id, *name;
};
const QList<BuiltIn> &builtIns();

// What can have a sound. The ids are also used in the settings file.
enum Event { ActionOk, ActionFailed, LoopOk, LoopFailed, PhoneFound, PhoneLost, PersonNeeded };
struct EventInfo {
    Event event;
    const char *id, *name, *standard;
    int priority;
};
const QList<EventInfo> &events();

// sounds: event id -> sound. Missing ones keep the standard sound. volume: 0-100
void configure(const QHash<QString, QString> &sounds, int volume);

QString name(const QString &sound);     // for people
QString problem(const QString &sound);  // empty if it can be played

// One sound plays at a time. A sound of a higher priority cuts off the one that
// is playing; others are skipped.
constexpr int kStepPriority = 3;  // of a sound step in a loop
quint64 claim(int priority);      // 0 = something as important is playing
bool holds(quint64 claim);        // false once a more important sound took over
void release(quint64 claim);

// These don't wait, and are for the main thread.
void play(Event event);
void preview(const QString &sound, int volume);  // cuts off any other sound

// The command that plays the sound, for waiting until it ends.
bool command(const QString &sound, int volume, QString *program, QStringList *args, QString *error);

} // namespace Sound
