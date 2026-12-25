#include "Adb.h"

#include <QElapsedTimer>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>

namespace Adb {

static const QString kSep = QStringLiteral("__ANT_SEP__");

QString path()
{
    static const QString p = [] {
        QString found = QStandardPaths::findExecutable("adb");
        return found.isEmpty() ? QStringLiteral("adb") : found;
    }();
    return p;
}

Result run(const QStringList &args, const QString &serial, int timeoutMs)
{
    Result r;
    QStringList full;
    if (!serial.isEmpty())
        full << "-s" << serial;
    full << args;

    QProcess p;
    p.start(path(), full);
    if (!p.waitForStarted(5000)) {
        r.started = false;
        r.err = QStringLiteral("adb not found. Install it with: sudo apt install adb");
        return r;
    }
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(1000);
        r.timedOut = true;
        r.err = QStringLiteral("adb timed out");
    }
    r.code = p.exitCode();
    r.out = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    r.err += QString::fromUtf8(p.readAllStandardError()).trimmed();
    return r;
}

Result shell(const QString &serial, const QString &command, int timeoutMs)
{
    return run({"shell", command}, serial, timeoutMs);
}

QList<Entry> listDevices(QString *error)
{
    QList<Entry> list;
    Result r = run({"devices", "-l"}, {}, 15000);
    if (!r.started || r.timedOut || r.code != 0) {
        if (error)
            *error = r.err.isEmpty() ? QStringLiteral("adb devices failed") : r.err;
        return list;
    }
    const auto lines = r.out.split('\n');
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith('*') || line.startsWith("List of devices"))
            continue;
        const QStringList parts = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (parts.size() < 2)
            continue;
        Entry e;
        e.serial = parts[0];
        e.state = parts[1] == "no" ? QStringLiteral("no permissions") : parts[1];
        for (const QString &p : parts.mid(2)) {
            if (p.startsWith("model:"))
                e.model = p.mid(6).replace('_', ' ');
        }
        const bool wireless = e.serial.contains(':') || e.serial.startsWith("adb-")
                              || e.serial.contains("._adb-tls");
        e.transport = wireless ? "wifi" : "usb";
        list << e;
    }
    return list;
}

static int parseAirplane(const QString &v)
{
    const QString t = v.trimmed();
    return t == "1" ? 1 : t == "0" ? 0 : -1;
}

Info deviceInfo(const QString &serial)
{
    const QStringList cmds = {
        "getprop ro.product.manufacturer",
        "getprop ro.product.model",
        "getprop ro.build.version.release",
        "getprop ro.build.version.sdk",
        "settings get global airplane_mode_on",
        "dumpsys battery 2>/dev/null | grep -m1 ' level:'",
        "dumpsys battery 2>/dev/null | grep -m1 -E 'AC powered: true|USB powered: true|Wireless powered: true'",
    };
    Info info;
    Result r = shell(serial, cmds.join("; echo " + kSep + "; "), 10000);
    if (r.timedOut || (r.code != 0 && r.out.isEmpty()))
        return info;
    QStringList f = r.out.split(kSep);
    for (auto &s : f)
        s = s.trimmed();
    while (f.size() < 7)
        f << QString();
    info.ok = true;
    info.manufacturer = f[0];
    info.model = f[1];
    info.android = f[2];
    info.sdk = f[3].toInt();
    info.airplane = parseAirplane(f[4]);
    if (f[5].contains(':')) {
        bool ok = false;
        int lvl = f[5].section(':', 1).trimmed().toInt(&ok);
        if (ok)
            info.battery = lvl;
    }
    info.charging = !f[6].isEmpty();
    return info;
}

int getAirplane(const QString &serial)
{
    return parseAirplane(shell(serial, "settings get global airplane_mode_on", 8000).out);
}

bool setAirplane(const QString &serial, bool on, QString *message)
{
    const QString word = on ? "enable" : "disable";
    Result r = shell(serial, "cmd connectivity airplane-mode " + word, 10000);
    if (r.timedOut || !r.started) {
        *message = r.err;
        return false;
    }
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 3000) {
        if (getAirplane(serial) == (on ? 1 : 0)) {
            *message = QStringLiteral("cmd connectivity");
            return true;
        }
        QThread::msleep(300);
    }
    QString detail = (r.out + '\n' + r.err).trimmed().section('\n', 0, 0);
    if (detail.isEmpty())
        detail = QStringLiteral("state did not change");
    *message = QString("cmd connectivity airplane-mode %1 failed: %2 (requires Android 10+)")
                   .arg(word, detail);
    return false;
}

QString publicIp(const QString &serial, QString *error)
{
    // Runs on the phone, so the answer is the phone's own outgoing address.
    // Tries three IPv4-only services. Uses curl when the phone has it, else
    // toybox nc; nc's stdin is held open briefly because toybox nc gives up
    // as soon as its input ends, before the reply arrives.
    // Prints "IP:<addr>" on success or "ERR:<last error>".
    static const QString cmd = QStringLiteral(
        "for h in api.ipify.org ipv4.icanhazip.com checkip.amazonaws.com; do "
        "if command -v curl >/dev/null 2>&1; then "
        "r=$(curl -4 -sS -m 5 \"http://$h/\" 2>&1); "
        "else "
        "r=$( (printf 'GET / HTTP/1.1\\r\\nHost: %s\\r\\nUser-Agent: curl/8\\r\\nConnection: close\\r\\n\\r\\n' \"$h\"; sleep 4)"
        " | toybox nc -w 5 \"$h\" 80 2>&1); "
        "fi; "
        "r=$(echo \"$r\" | tr -d '\\r' | tail -n 1); "
        "case \"$r\" in *[0-9].*[0-9].*[0-9].*[0-9]) echo \"IP:$r\"; exit 0;; esac; "
        "e=\"$h: $r\"; "
        "done; echo \"ERR:$e\"");
    static const QRegularExpression ipv4("^(25[0-5]|2[0-4]\\d|1?\\d?\\d)(\\.(25[0-5]|2[0-4]\\d|1?\\d?\\d)){3}$");

    Result r = shell(serial, cmd, 45000);
    QString raw;
    for (const QString &line : r.out.split('\n')) {
        const QString l = line.trimmed();
        if (l.startsWith("IP:") && ipv4.match(l.mid(3)).hasMatch())
            return l.mid(3);
        if (l.startsWith("ERR:"))
            raw = l.mid(4).trimmed();
    }
    if (error) {
        if (r.timedOut)
            *error = QStringLiteral("no internet: lookup timed out");
        else if (raw.contains("resolve host", Qt::CaseInsensitive) || raw.contains("bad address", Qt::CaseInsensitive))
            *error = QStringLiteral("no internet: DNS lookup failed (") + raw.section(':', 0, 0) + ")";
        else if (raw.contains("timed out", Qt::CaseInsensitive) || raw.contains("unreachable", Qt::CaseInsensitive)
                 || raw.contains("Failed to connect", Qt::CaseInsensitive) || raw.contains("refused", Qt::CaseInsensitive))
            *error = QStringLiteral("no internet: ") + raw.section(':', 1).trimmed().left(90);
        else if (raw.isEmpty())
            *error = r.err.isEmpty() ? QStringLiteral("no answer from the IP services") : r.err.left(90);
        else
            *error = QStringLiteral("unexpected answer from ") + raw.left(90);
    }
    return {};
}

QByteArray screenshot(const QString &serial, QString *error)
{
    QProcess p;
    p.start(path(), {"-s", serial, "exec-out", "screencap", "-p"});
    if (!p.waitForStarted(5000)) {
        *error = "adb not found";
        return {};
    }
    if (!p.waitForFinished(10000)) {
        p.kill();
        p.waitForFinished(1000);
        *error = "the phone did not send its screen in time";
        return {};
    }
    const QByteArray data = p.readAllStandardOutput();
    // Some phones print a warning before the picture.
    const qsizetype start = data.indexOf("\x89PNG");
    if (start < 0) {
        *error = "the phone did not send its screen";
        return {};
    }
    return data.mid(start);
}

bool connectDevice(QString address, QString *message)
{
    if (!address.contains(':'))
        address += ":5555";
    Result r = run({"connect", address}, {}, 12000);
    *message = r.out.isEmpty() ? r.err : r.out;
    return r.code == 0 && message->contains("connected") && !message->contains("cannot")
           && !message->contains("failed");
}

bool disconnectDevice(const QString &address, QString *message)
{
    Result r = run({"disconnect", address}, {}, 8000);
    *message = r.out.isEmpty() ? r.err : r.out;
    return r.code == 0;
}

} // namespace Adb
