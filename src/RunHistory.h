#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

// How the loops went that ran before, in ~/.local/share/ant_manager/runs. For those
// that failed there is a picture of the phone's screen. Safe to use from any thread.
namespace RunHistory {

static constexpr int kKeep = 200;  // runs, with their pictures

struct Entry {
    QString id;                 // also the name of its picture
    QDateTime started, ended;
    QString loop, serial, phone;
    QString result;             // finished, failed or stopped
    int round = 0, rounds = 0;  // rounds: 0 = until stopped
    int skipped = 0;
    QString summary;            // for people. Does not have typed text or commands
    bool picture = false;
};

QString directory();
QString picturePath(const QString &id);
// Adds a run, and deletes the oldest ones. picture: an image as the phone sends it, or empty.
bool add(Entry entry, const QByteArray &picture, QString *error);
QList<Entry> entries();  // the oldest first
bool clear(QString *error);

} // namespace RunHistory
