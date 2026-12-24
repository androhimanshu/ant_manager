#include "IpHistory.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QStandardPaths>
#include <QStringList>

namespace {

QMutex lock;
bool loaded = false;
QHash<QString, QString> last;  // serial -> address

QString field(QString s)
{
    s.replace('\n', ' ').replace('\r', ' ').replace('"', "\"\"");
    return '"' + s + '"';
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

} // namespace

QString IpHistory::path()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/ant_manager/ip-history.csv";
}

bool IpHistory::add(const QString &serial, const QString &phone, const QString &ip, QString *error)
{
    QMutexLocker l(&lock);
    error->clear();
    if (!loaded) {
        for (const Entry &e : read())
            last[e.serial] = e.ip;
        loaded = true;
    }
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
        text = "Time,Phone,Serial number,Public IP\n";
    } else if (f.seek(f.size() - 1) && f.read(1) != "\n") {
        text = "\n";  // the file was edited by hand
    }
    text += QStringList{QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"), field(phone), field(serial),
                        field(ip)}.join(',').toUtf8() + '\n';
    if (f.write(text) != text.size() || !f.flush()) {
        *error = f.errorString();
        return false;
    }
    last[serial] = ip;
    return true;
}

QList<IpHistory::Entry> IpHistory::entries()
{
    QMutexLocker l(&lock);
    return read();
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
    loaded = true;
    return true;
}
