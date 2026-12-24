#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

// The public addresses each phone has had, in ~/.local/share/ant_manager/ip-history.csv.
// Each entry is deleted kKeepSeconds after it was recorded. Safe to use from any thread.
namespace IpHistory {

constexpr qint64 kKeepSeconds = 36 * 60 * 60;

struct Entry {
    QDateTime time;
    QString phone, serial, ip;

    qint64 secondsLeft() const { return kKeepSeconds - time.secsTo(QDateTime::currentDateTime()); }
};

QString path();
// Records the address unless it is the last one recorded for the phone.
// Returns whether it was added. error stays empty if there was nothing to add.
bool add(const QString &serial, const QString &phone, const QString &ip, QString *error);
// Deletes the entries whose time is up. Cheap if there are none, so call it often.
// Returns whether any were deleted. A failure is reported once.
bool removeExpired(QString *error);
QList<Entry> entries();  // oldest first, without those whose time is up
bool clear(QString *error);

} // namespace IpHistory
