#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

// Blocking wrappers around the `adb` command-line tool.
// Safe to call from any worker thread (each call owns its QProcess).
namespace Adb {

struct Result {
    int code = -1;
    QString out, err;
    bool started = true;
    bool timedOut = false;
};

struct Entry {
    QString serial, state, model, transport;
};

struct Info {
    bool ok = false;
    QString manufacturer, model, android;
    int sdk = 0, airplane = -1, battery = -1;
    bool charging = false;
};

QString path();
Result run(const QStringList &args, const QString &serial = {}, int timeoutMs = 15000);
Result shell(const QString &serial, const QString &command, int timeoutMs = 15000);

QList<Entry> listDevices(QString *error);
Info deviceInfo(const QString &serial);

// airplane_mode_on: 1, 0, or -1 if unreadable
int getAirplane(const QString &serial);

// Runs `cmd connectivity airplane-mode enable|disable`, then reads the
// setting back for up to 3 s. Returns true only when the change is confirmed.
bool setAirplane(const QString &serial, bool on, QString *message);

// The phone's own public IP, fetched on the phone (curl, else toybox nc).
QString publicIp(const QString &serial, QString *error);

// A PNG picture of the screen. Empty if it failed.
QByteArray screenshot(const QString &serial, QString *error);

bool connectDevice(QString address, QString *message);
bool disconnectDevice(const QString &address, QString *message);

} // namespace Adb
