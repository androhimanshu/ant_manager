#include "Schedule.h"

#include "Loop.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

// False if a part of the text is not a time.
static bool readTimes(const QString &text, QList<QTime> *times)
{
    static const QRegularExpression separator("[,\\s]+");
    for (const QString &part : text.split(separator, Qt::SkipEmptyParts)) {
        const QTime t = QTime::fromString(part, "H:mm");
        if (!t.isValid())
            return false;
        if (!times->contains(t))
            *times << t;
    }
    return !times->isEmpty();
}

QString Schedule::problem() const
{
    if (loop.isEmpty())
        return "Choose a loop.";
    if (!(days & kEveryDay))
        return "Choose at least one day.";
    if (!repeats) {
        QList<QTime> t;
        return readTimes(times, &t) ? QString() : QString("Write the times like this: 09:00, 18:30");
    }
    if (minutes < 1 || minutes > kMaxMinutes)
        return QString("The minutes must be 1 to %1.").arg(kMaxMinutes);
    bool valid = true;
    if (!between.trimmed().isEmpty())
        LoopStep::isTime({}, between, &valid);
    return valid ? QString() : QString("Write the hours like this: 09:00-17:00");
}

QList<QTime> Schedule::timesOfDay() const
{
    QList<QTime> list;
    if (!repeats) {
        readTimes(times, &list);
    } else {
        int from = 0, length = 24 * 60;  // in minutes
        const QStringList parts = between.split('-');
        if (parts.size() == 2) {
            const auto minute = [](const QString &t) { return QTime(0, 0).secsTo(QTime::fromString(t.trimmed(), "H:mm")) / 60; };
            from = minute(parts[0]);
            length = (minute(parts[1]) - from + 24 * 60) % (24 * 60);  // it can go past midnight
        }
        for (int m = 0; m < length; m += qMax(1, minutes))
            list << QTime(0, 0).addSecs((from + m) % (24 * 60) * 60);
    }
    std::sort(list.begin(), list.end());
    return list;
}

QDateTime Schedule::next(const QDateTime &after) const
{
    if (!problem().isEmpty())
        return {};
    const QList<QTime> list = timesOfDay();
    for (int i = 0; i <= 7; ++i) {
        const QDate day = after.date().addDays(i);
        if (!(days & (1 << (day.dayOfWeek() - 1))))
            continue;
        for (const QTime &t : list) {
            const QDateTime at(day, t);
            if (at > after)
                return at;
        }
    }
    return {};
}

static QString daysText(int days)
{
    if ((days & Schedule::kEveryDay) == Schedule::kEveryDay)
        return "Every day";
    const QLocale english(QLocale::English);
    QStringList parts;
    for (int d = 0; d < 7; ++d) {
        if (!(days & (1 << d)))
            continue;
        int last = d;
        while (last < 6 && days & (1 << (last + 1)))
            ++last;
        const auto name = [&](int day) { return english.dayName(day + 1, QLocale::ShortFormat); };
        if (last - d >= 2) {
            parts << name(d) + "-" + name(last);
            d = last;
        } else {
            parts << name(d);
        }
    }
    return parts.join(", ");
}

QString Schedule::describe() const
{
    if (!repeats) {
        QStringList t;
        for (const QTime &time : timesOfDay())
            t << time.toString("HH:mm");
        return daysText(days) + " at " + t.join(", ");
    }
    const QString every = minutes % 60 ? QString("every %1 min").arg(minutes) : QString("every %1 h").arg(minutes / 60);
    return daysText(days) + ", " + every + (between.trimmed().isEmpty() ? QString() : ", " + between.trimmed());
}

namespace ScheduleStore {

QString path()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/ant_manager/schedule.json";
}

QList<Schedule> load()
{
    QList<Schedule> list;
    QFile f(path());
    if (!f.open(QIODevice::ReadOnly))
        return list;
    for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).object().value("schedules").toArray()) {
        Schedule s;
        s.on = v["on"].toBool(true);
        s.loop = v["loop"].toString();
        for (const QJsonValue &serial : v["phones"].toArray())
            s.serials << serial.toString();
        s.repeats = v["repeats"].toBool();
        s.times = v["times"].toString(s.times);
        s.minutes = v["minutes"].toInt(s.minutes);
        s.between = v["between"].toString();
        s.days = v["days"].toInt(s.days);
        list << s;
    }
    return list;
}

bool save(const QList<Schedule> &list, QString *error)
{
    QJsonArray a;
    for (const Schedule &s : list)
        a.append(QJsonObject{{"on", s.on}, {"loop", s.loop}, {"phones", QJsonArray::fromStringList(s.serials)},
                             {"repeats", s.repeats}, {"times", s.times}, {"minutes", s.minutes},
                             {"between", s.between}, {"days", s.days}});
    QDir().mkpath(QFileInfo(path()).absolutePath());
    QSaveFile f(path());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(QJsonObject{{"schedules", a}}).toJson());
        if (f.commit())
            return true;
    }
    *error = f.errorString();
    return false;
}

int uses(const QString &loop)
{
    int n = 0;
    for (const Schedule &s : load())
        n += s.loop == loop;
    return n;
}

void renameLoop(const QString &from, const QString &to)
{
    if (!uses(from))
        return;
    QList<Schedule> list = load();
    for (Schedule &s : list)
        if (s.loop == from)
            s.loop = to;
    QString ignored;
    save(list, &ignored);
}

} // namespace ScheduleStore
