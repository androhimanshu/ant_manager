#pragma once

#include <QDateTime>
#include <QList>
#include <QString>

// The public addresses each phone has had, in ~/.local/share/ant_manager/ip-history.csv.
// Safe to use from any thread.
namespace IpHistory {

struct Entry {
    QDateTime time;
    QString phone, serial, ip;
};

QString path();
// Records the address unless it is the last one recorded for the phone.
// Returns whether it was added. error stays empty if there was nothing to add.
bool add(const QString &serial, const QString &phone, const QString &ip, QString *error);
QList<Entry> entries();  // oldest first
bool clear(QString *error);

} // namespace IpHistory
