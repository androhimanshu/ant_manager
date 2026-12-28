#pragma once

#include <QDateTime>
#include <QObject>

#include <memory>

class DeviceManager;
class LoopRunner;
class QLockFile;
class QTimer;
struct Schedule;

// Starts loops at the times in ScheduleStore. If Ant Manager runs twice, such as the
// dashboard and the service without a window, only one of them does.
class Scheduler : public QObject
{
    Q_OBJECT
public:
    Scheduler(DeviceManager *manager, LoopRunner *runner, QObject *parent = nullptr);
    ~Scheduler() override;

    void begin();  // from now on, look at the clock
    // Starts what was due since the last call.
    void check(const QDateTime &now);

signals:
    // A loop could not start, on this phone or, if it is empty, at all.
    void notStarted(const QString &loop, const QString &phone, const QString &why);

private:
    bool isMine();
    void start(const Schedule &schedule);

    DeviceManager *m_manager;
    LoopRunner *m_runner;
    QTimer *m_timer;
    std::unique_ptr<QLockFile> m_lock;
    bool m_told = false;
    QDateTime m_last;
};
