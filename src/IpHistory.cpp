#include "IpHistory.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>

namespace {

QMutex lock;
bool loaded = false;
QHash<QString, QString> last;  // serial -> address
QDateTime nextCheck;           // when the next entry expires, invalid = none does
bool failed = false;           // to delete entries, and that was reported

const char kHeadings[] = "Time,Phone,Serial number,Public IP\n";

QString field(QString s)
{
    s.replace('\n', ' ').replace('\r', ' ').replace('"', "\"\"");
    return '"' + s + '"';
}

QByteArray line(const IpHistory::Entry &e)
{
    return QStringList{e.time.toString("yyyy-MM-dd HH:mm:ss"), field(e.phone), field(e.serial), field(e.ip)}
               .join(',').toUtf8() + '\n';
}

QStringList split(const QString &line)
{
    QStringList out{QString()};
    bool quoted = false;
    for (int i = 0; i < line.size(); ++i) {
        const QChar c = line[i];
        if (c == '"' && quoted && i + 1 < line.size() && line[i + 1] == '"') {
            out.last() += c;
            ++i;
        } else if (c == '"') {
            quoted = !quoted;
        } else if (c == ',' && !quoted) {
            out << QString();
        } else {
            out.last() += c;
        }
    }
    return out;
}

QList<IpHistory::Entry> read()
{
    QList<IpHistory::Entry> list;
    QFile f(IpHistory::path());
    if (!f.open(QIODevice::ReadOnly))
        return list;
    while (!f.atEnd()) {
        const QStringList v = split(QString::fromUtf8(f.readLine()).trimmed());
        const QDateTime time = QDateTime::fromString(v[0], "yyyy-MM-dd HH:mm:ss");
        if (v.size() >= 4 && time.isValid())  // not the headings
            list.append({time, v[1], v[2], v[3]});
    }
    return list;
}

// Deletes what has expired, and finds out when to look again.
bool prune(QString *error)
{
    const QList<IpHistory::Entry> all = read();
    QList<IpHistory::Entry> kept;
    last.clear();
    nextCheck = {};
    for (const IpHistory::Entry &e : all) {
        if (e.secondsLeft() <= 0)
            continue;
        kept.append(e);
        last[e.serial] = e.ip;
        const QDateTime end = e.time.addSecs(IpHistory::kKeepSeconds);
        if (!nextCheck.isValid() || end < nextCheck)
            nextCheck = end;
    }
    loaded = true;
    if (kept.size() == all.size())
        return false;
    QSaveFile f(IpHistory::path());
    bool ok = f.open(QIODevice::WriteOnly);
    if (ok) {
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        f.write(kHeadings);
        for (const IpHistory::Entry &e : kept)
            f.write(line(e));
        ok = f.commit();
    }
    if (!ok) {
        if (!failed)
            *error = f.errorString();
        nextCheck = QDateTime::currentDateTime().addSecs(60);  // try again
    }
    failed = !ok;
    return ok;
}

bool pruneIfDue(QString *error)
{
    const bool due = !loaded || (nextCheck.isValid() && nextCheck <= QDateTime::currentDateTime());
    return due && prune(error);
}

} // namespace

QString IpHistory::path()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/ant_manager/ip-history.csv";
}

bool IpHistory::add(const QString &serial, const QString &phone, const QString &ip, QString *error)
{
    QMutexLocker l(&lock);
    error->clear();
    QString pruneError;
    pruneIfDue(&pruneError);
    if (!pruneError.isEmpty())
        failed = false;  // so that removeExpired() reports it
    if (last.value(serial) == ip)
        return false;
    QDir().mkpath(QFileInfo(path()).absolutePath());
    QFile f(path());
    if (!f.open(QIODevice::ReadWrite | QIODevice::Append)) {
        *error = f.errorString();
        return false;
    }
    QByteArray text;
    if (f.size() == 0) {
        f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        text = kHeadings;
    } else if (f.seek(f.size() - 1) && f.read(1) != "\n") {
        text = "\n";  // the file was edited by hand
    }
    const Entry e{QDateTime::currentDateTime(), phone, serial, ip};
    text += line(e);
    if (f.write(text) != text.size() || !f.flush()) {
        *error = f.errorString();
        return false;
    }
    last[serial] = ip;
    if (!nextCheck.isValid())
        nextCheck = e.time.addSecs(kKeepSeconds);
    return true;
}

QList<IpHistory::Entry> IpHistory::entries()
{
    QMutexLocker l(&lock);
    QList<Entry> list = read();
    list.removeIf([](const Entry &e) { return e.secondsLeft() <= 0; });
    return list;
}

bool IpHistory::removeExpired(QString *error)
{
    QMutexLocker l(&lock);
    error->clear();
    return pruneIfDue(error);
}

bool IpHistory::clear(QString *error)
{
    QMutexLocker l(&lock);
    QFile f(path());
    if (f.exists() && !f.remove()) {
        *error = f.errorString();
        return false;
    }
    last.clear();
    nextCheck = {};
    loaded = true;
    return true;
}
