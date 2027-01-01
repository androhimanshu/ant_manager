#pragma once

#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>

// The page that Chromium shows on a phone.
struct Page {
    bool known = false;          // false = Chromium is closed, or can't report it
    bool foreground = false;     // Chromium is in front on the phone
    bool incognito = false;
    int tab = -1;                // Chromium's number of the tab, -1 = not reported
    QString url, title;          // empty url = no page, e.g. in the tab switcher

    bool operator==(const Page &o) const
    {
        return known == o.known && foreground == o.foreground && incognito == o.incognito && url == o.url
               && title == o.title && tab == o.tab;
    }
    QJsonObject toJson() const;
};

// What the loop on a phone is doing, or how the last one ended.
struct LoopInfo {
    bool running = false, failed = false;  // both: it runs, but needs a person
    int round = 0, rounds = 0;             // current round and total (0 = until stopped)
    QString text;
};

// Snapshot of one phone as seen over adb. Plain value type: copied freely
// between the worker threads and the GUI thread.
struct Device {
    QString serial;
    QString state = "unknown";   // device / unauthorized / offline / ...
    QString transport = "usb";   // usb / wifi
    QString manufacturer, model, android;
    int sdk = 0;
    int battery = -1;            // -1 = unknown
    bool charging = false;
    int airplane = -1;           // -1 unknown, 0 off, 1 on

    bool busy = false;
    QString busyText;

    QString lastAction;
    int lastOk = -1;             // -1 none yet, 0 failed, 1 ok
    QString lastMessage;
    qint64 lastTime = 0;         // ms since epoch
    int actionsOk = 0, actionsFailed = 0;

    QString publicIp;            // empty = unknown / no connection
    QString ipError;
    bool ipChecking = false;
    bool ipReconnecting = false; // waiting for the network after airplane mode
    qint64 ipCheckedAt = 0;      // ms since epoch of last attempt

    Page page;
    LoopInfo loop;

    bool online() const { return state == QLatin1String("device"); }
    QString title() const;
    QJsonObject toJson() const;
};

Q_DECLARE_METATYPE(Device)
using DeviceList = QList<Device>;
