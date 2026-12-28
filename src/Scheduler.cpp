#include "Scheduler.h"

#include "DeviceManager.h"
#include "LoopRunner.h"
#include "Schedule.h"

#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QTimer>

static constexpr int kCheckMs = 2000;
// Later than this, such as after the computer was asleep, it is left out.
static constexpr int kMaxLateSeconds = 120;

Scheduler::Scheduler(DeviceManager *manager, LoopRunner *runner, QObject *parent)
    : QObject(parent), m_manager(manager), m_runner(runner), m_timer(new QTimer(this))
{
    connect(m_timer, &QTimer::timeout, this, [this] { check(QDateTime::currentDateTime()); });
}

Scheduler::~Scheduler() = default;

void Scheduler::begin()
{
    m_last = QDateTime::currentDateTime();
    m_timer->start(kCheckMs);
}

bool Scheduler::isMine()
{
    if (!m_lock) {
        const QString path = ScheduleStore::path() + ".lock";
        QDir().mkpath(QFileInfo(path).absolutePath());
        m_lock.reset(new QLockFile(path));
        m_lock->setStaleLockTime(0);  // it can be held for days. One of a program that ended is still noticed
    }
    if (m_lock->isLocked() || m_lock->tryLock())
        return true;
    if (!m_told) {
        m_told = true;
        emit m_manager->logMessage("info", "Another Ant Manager is running and starts the scheduled loops.");
    }
    return false;
}

void Scheduler::check(const QDateTime &now)
{
    const QDateTime last = m_last;
    if (last.isValid() && now <= last && last.secsTo(now) > -60)
        return;  // the clock was corrected a little. Nothing should start twice
    m_last = now;
    if (!last.isValid() || now < last)
        return;
    const QList<Schedule> list = ScheduleStore::load();
    if (list.isEmpty() || !isMine())
        return;
    for (const Schedule &s : list) {
        if (!s.on)
            continue;
        QDateTime due = s.next(last);
        if (!due.isValid() || due > now)
            continue;
        if (due.secsTo(now) > kMaxLateSeconds) {
            // One of several can still be recent.
            const QDateTime recent = s.next(now.addSecs(-kMaxLateSeconds));
            if (!recent.isValid() || recent > now) {
                const QString why = "the computer was asleep or busy at " + due.toString("HH:mm");
                emit m_manager->logMessage("fault", QString("Schedule: loop \"%1\" not started, %2").arg(s.loop, why));
                emit notStarted(s.loop, {}, why);
                continue;
            }
        }
        start(s);
    }
}

void Scheduler::start(const Schedule &schedule)
{
    const QString &name = schedule.loop;
    const auto fail = [&](const QString &phone, const QString &why) {
        emit m_manager->logMessage("fault", QString("Schedule: loop \"%1\" not started%2: %3")
                                                .arg(name, phone.isEmpty() ? QString() : " on " + phone, why));
        emit notStarted(name, phone, why);
    };
    Loop loop;
    QString error;
    if (!LoopStore::load(name, &loop, &error))
        return fail({}, error);
    QStringList serials = schedule.serials;
    if (serials.isEmpty())
        for (const Device &d : m_manager->snapshot())
            if (d.online())
                serials << d.serial;
    if (serials.isEmpty())
        return fail({}, "no phone is connected");
    for (const QString &serial : std::as_const(serials)) {
        const auto d = m_manager->get(serial);
        const QString phone = d ? d->title() : serial;
        // This is normal for one that takes longer than the time between two.
        if (schedule.repeats && m_runner->isRunning(serial))
            emit m_manager->logMessage("info", QString("Schedule: loop \"%1\" left out on %2, as a loop is still running there").arg(name, phone));
        else if (!m_runner->start(serial, loop, &error))
            fail(phone, error);
    }
}
