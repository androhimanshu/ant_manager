#include "RunHistory.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

namespace {

QMutex lock;

QString listPath() { return RunHistory::directory() + "/runs.json"; }

QList<RunHistory::Entry> read()
{
    QList<RunHistory::Entry> list;
    QFile f(listPath());
    if (!f.open(QIODevice::ReadOnly))
        return list;
    for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).array()) {
        const QJsonObject o = v.toObject();
        RunHistory::Entry e;
        e.id = QUuid::fromString(o.value("id").toString()).toString(QUuid::WithoutBraces);  // it becomes a file name
        e.started = QDateTime::fromString(o.value("started").toString(), Qt::ISODate);
        e.ended = QDateTime::fromString(o.value("ended").toString(), Qt::ISODate);
        e.loop = o.value("loop").toString();
        e.serial = o.value("serial").toString();
        e.phone = o.value("phone").toString();
        e.result = o.value("result").toString();
        e.round = o.value("round").toInt();
        e.rounds = o.value("rounds").toInt();
        e.skipped = o.value("skipped").toInt();
        e.summary = o.value("summary").toString();
        e.picture = o.value("picture").toBool();
        if (e.started.isValid())
            list << e;
    }
    return list;
}

bool write(const QList<RunHistory::Entry> &list, QString *error)
{
    QJsonArray a;
    for (const RunHistory::Entry &e : list)
        a.append(QJsonObject{{"id", e.id}, {"started", e.started.toString(Qt::ISODate)}, {"ended", e.ended.toString(Qt::ISODate)},
                             {"loop", e.loop}, {"serial", e.serial}, {"phone", e.phone}, {"result", e.result}, {"round", e.round},
                             {"rounds", e.rounds}, {"skipped", e.skipped}, {"summary", e.summary}, {"picture", e.picture}});
    QSaveFile f(listPath());
    if (f.open(QIODevice::WriteOnly)) {
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        f.write(QJsonDocument(a).toJson(QJsonDocument::Compact));
        if (f.commit())
            return true;
    }
    *error = f.errorString();
    return false;
}

// The phone's PNG can have several megabytes.
bool savePicture(const QString &id, const QByteArray &data)
{
    const QImage image = QImage::fromData(data);
    QSaveFile f(RunHistory::picturePath(id));
    if (image.isNull() || !f.open(QIODevice::WriteOnly))
        return false;
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);  // it can show anything
    return image.convertToFormat(QImage::Format_RGB888).save(&f, "JPG", 80) && f.commit();
}

} // namespace

QString RunHistory::directory()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/ant_manager/runs";
}

QString RunHistory::picturePath(const QString &id) { return directory() + '/' + id + ".jpg"; }

bool RunHistory::add(Entry entry, const QByteArray &picture, QString *error)
{
    QMutexLocker l(&lock);
    QDir().mkpath(directory());
    entry.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    entry.picture = !picture.isEmpty() && savePicture(entry.id, picture);
    QList<Entry> list = read();
    list << entry;
    QStringList old;
    while (list.size() > kKeep)
        old << list.takeFirst().id;
    if (!write(list, error)) {
        QFile::remove(picturePath(entry.id));
        return false;
    }
    for (const QString &id : std::as_const(old))
        QFile::remove(picturePath(id));
    return true;
}

QList<RunHistory::Entry> RunHistory::entries()
{
    QMutexLocker l(&lock);
    return read();
}

bool RunHistory::clear(QString *error)
{
    QMutexLocker l(&lock);
    const QList<Entry> list = read();
    if (!write({}, error))
        return !QFile::exists(listPath());
    for (const Entry &e : list)
        QFile::remove(picturePath(e.id));
    return true;
}
