#pragma once

#include <QDateTime>
#include <QMetaType>
#include <QList>
#include <QString>
#include <QStringList>
#include <QTime>

// When a loop starts by itself.
struct Schedule {
    bool on = true;
    QString loop;
    QStringList serials;      // empty = every phone that is online then
    bool repeats = false;     // false: at the times. true: every so many minutes
    QString times = "09:00";  // such as "09:00, 18:30"
    int minutes = 30;
    QString between;          // repeats: only then, such as "09:00-17:00". Empty = all day
    int days = kEveryDay;     // bit 0 = Monday
    static constexpr int kEveryDay = 0x7f, kMaxMinutes = 24 * 60;

    // Empty if it can be used. Doesn't check whether the loop exists.
    QString problem() const;
    // The first time after this one. Invalid if there is none.
    QDateTime next(const QDateTime &after) const;
    QString describe() const;  // such as "Mon-Fri at 09:00"

    // The times of a day, sorted.
    QList<QTime> timesOfDay() const;
};


Q_DECLARE_METATYPE(Schedule)
// They are in ~/.config/ant_manager/schedule.json.
namespace ScheduleStore {
QString path();
QList<Schedule> load();
bool save(const QList<Schedule> &list, QString *error);
// How many schedules start this loop.
int uses(const QString &loop);
void renameLoop(const QString &from, const QString &to);
} // namespace ScheduleStore
