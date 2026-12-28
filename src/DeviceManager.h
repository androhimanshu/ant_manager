#pragma once

#include "Device.h"
#include "Touch.h"

#include <QAtomicInt>
#include <QImage>
#include <QJsonObject>
#include <QMap>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QThreadPool>
#include <functional>
#include <memory>
#include <optional>

// Owns all device state. Blocking methods (refresh, perform, ...) are meant
// for worker threads; the *Async variants queue them on an internal pool.
// Actions on different phones run in parallel; actions on the same phone
// are serialised with a per-phone mutex. Signals are emitted from worker
// threads and arrive queued in the GUI thread.
class DeviceManager : public QObject
{
    Q_OBJECT
public:
    static const QStringList kActions; // toggle, enable, disable, cycle

    explicit DeviceManager(QObject *parent = nullptr);
    ~DeviceManager() override;

    DeviceList snapshot() const;
    std::optional<Device> get(const QString &serial) const;

    // Records what Chromium shows on a phone. Does not block.
    void setPage(const QString &serial, const Page &page);
    void setLoop(const QString &serial, const LoopInfo &loop);

    void setCycleDelay(double seconds);
    double cycleDelay() const;

    // ---- blocking (call from worker threads)
    void refresh();
    QJsonObject perform(const QString &serial, const QString &action, double delay = -1,
                        bool beep = true, const QString &source = "gui", bool waitIp = false);
    QJsonObject performMany(QStringList serials, const QString &action, double delay = -1,
                            const QString &source = "gui");
    // Runs a touch command in Chromium on the phone. *status is the HTTP status
    // that describes the outcome. Waits until the phone has finished the input.
    QJsonObject touch(const QString &serial, const QString &command, const Touch::Params &params,
                      const QString &source, int *status);
    // Shows a page in Chromium without waiting for it to load. Loads it in the
    // given tab if that is the one that is open.
    // tab: the one to use, if it is shown. newTab: always opens another one, which later calls leave alone.
    bool openUrl(const QString &serial, const QString &url, int tab, QString *error, bool newTab = false);
    // Presses back or enter, if Chromium is in front.
    bool pressKey(const QString &serial, const QString &key, QString *error);
    // Fetches the public IP, retrying for up to waitSeconds while the network comes up.
    QString checkPublicIp(const QString &serial, int waitSeconds = 0);

    // ---- non-blocking
    void refreshAsync();
    void performAsync(const QString &serial, const QString &action);
    void performManyAsync(const QString &action);
    // Calls done on the GUI thread, unless context has been deleted by then.
    void touchAsync(const QString &serial, const QString &command, const Touch::Params &params,
                    QObject *context, std::function<void(const QJsonObject &)> done);
    // A PNG picture of the phone's screen, or an error. Calls done as touchAsync() does.
    void screenshotAsync(const QString &serial, QObject *context,
                         std::function<void(const QByteArray &png, const QString &error)> done);
    // The same as an image.
    void pictureAsync(const QString &serial, QObject *context,
                      std::function<void(const QImage &picture, const QString &error)> done);
    // Taps, swipes or presses a key in whatever is in front, also outside Chromium:
    // see Touch::pointerCommand() and Touch::keyCommand().
    void inputAsync(const QString &serial, const QString &busyText, const QString &shellCommand, QObject *context,
                    std::function<void(const QString &error)> done);
    void checkPublicIpAsync(const QString &serial, int waitSeconds = 0);

signals:
    void devicesChanged(const DeviceList &devices);
    void logMessage(const QString &level, const QString &message); // ok/info/fault/api
    void actionFinished(const QJsonObject &result);  // includes "beep"
    void ipHistoryChanged();                         // an entry was added, or its time was up
    void batchFinished(const QJsonObject &result);
    void pageChanged(const QString &serial, const Page &page);
    void touchFinished(const QJsonObject &result);   // taps, swipes and typing only

private:
    void emitDevices();
    bool runInput(const QString &serial, const QString &busyText, const QString &shellCommand, QString *error);
    void setBusy(const QString &serial, bool busy, const QString &text = {});
    std::shared_ptr<QMutex> deviceLock(const QString &serial);
    bool runAction(const QString &serial, const QString &action, double delay, QString *message,
                   int *finalState);

    mutable QMutex m_lock;
    QMap<QString, Device> m_devices;
    QMap<QString, std::shared_ptr<QMutex>> m_devLocks;
    QAtomicInt m_refreshing = 0;
    QAtomicInt m_stopping = 0;  // app is closing: finish quickly, start nothing new
    double m_cycleDelay = 3.0;
    QThreadPool m_pool;    // actions + device scans
    QThreadPool m_ipPool;  // public-IP checks (can wait ~30 s; kept apart so they never stall the above)
};
