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
enum Event { ActionOk, ActionFailed, LoopOk, LoopFailed, PhoneFound, PhoneLost };
struct EventInfo {
    Event event;
    const char *id, *name, *standard;
};
const QList<EventInfo> &events();

// sounds: event id -> sound. Missing ones keep the standard sound. volume: 0-100
void configure(const QHash<QString, QString> &sounds, int volume);

QString name(const QString &sound);     // for people
QString problem(const QString &sound);  // empty if it can be played

// These don't wait. A volume of -1 is the one from the settings.
void play(Event event);
void play(const QString &sound, int volume = -1);

// The command that plays the sound, for waiting until it ends.
bool command(const QString &sound, int volume, QString *program, QStringList *args, QString *error);

} // namespace Sound
