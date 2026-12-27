#include "Fixture.h"

#include "Adb.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

static QString s_folder;

FakePhones::FakePhones() : m_dir(new QTemporaryDir), m_pages(new QProcess)
{
    s_folder = m_dir->path();
    qputenv("ANT_FAKE_DIR", s_folder.toUtf8());
    qputenv("PATH", QByteArray(FAKE_PHONE "/bin:") + qgetenv("PATH"));
    for (const char *kind : {"CONFIG", "DATA", "CACHE"}) {
        const QString path = s_folder + "/" + QString(kind).toLower();
        QDir().mkpath(path + "/ant_manager");
        qputenv(QByteArray("XDG_") + kind + "_HOME", path.toUtf8());
    }
    QFile config(s_folder + "/config/ant_manager/config.json");
    if (config.open(QIODevice::WriteOnly))
        config.write(R"({"sound": false, "autostart_server": false, "poll_interval": 1})");

    m_pages->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    m_pages->start("python3", {"-I", FAKE_PHONE "/pages.py"});
    m_pages->waitForReadyRead(10000);
}

FakePhones::~FakePhones()
{
    m_pages->closeWriteChannel();
    if (!m_pages->waitForFinished(3000))
        m_pages->kill();
    delete m_pages;
    delete m_dir;
}

bool FakePhones::ready(QString *error) const
{
    if (!m_pages->readAllStandardOutput().startsWith("ready"))
        *error = "the simulated phones did not start";
    else if (QFileInfo(Adb::path()).canonicalFilePath() != QFileInfo(FAKE_PHONE "/bin/adb").canonicalFilePath())
        *error = "the app would use the real adb: " + Adb::path();
    else if (!LoopStore::directory().startsWith(s_folder))
        *error = "the app would use the real loops: " + LoopStore::directory();
    return error->isEmpty();
}

static QStringList lines(const QString &name)
{
    QFile f(s_folder + "/" + name);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts) : QStringList();
}

QStringList FakePhones::calls(const QString &serial) { return lines(serial + ".calls"); }
QStringList FakePhones::sounds() { return lines("sounds"); }

void FakePhones::clear()
{
    for (int i = 1; i <= 4; ++i)
        for (const char *what : {"calls", "closed", "captcha"})
            QFile::remove(QString("%1/FAKE%2.%3").arg(s_folder).arg(i).arg(what));
    QFile::remove(s_folder + "/sounds");
}

LoopStep step(const QString &type, const QString &text, int count)
{
    LoopStep s;
    s.type = type;
    s.text = text;
    s.count = count;
    s.seconds = 5;
    return s;
}

LoopStep set(const QString &name, const QString &value, const QString &from)
{
    LoopStep s = step("set", value);
    s.name = name;
    s.from = from;
    return s;
}

LoopStep ifVariable(const QString &name, const QString &compare, const QString &value)
{
    LoopStep s = step("if", value);
    s.check = "variable";
    s.name = name;
    s.compare = compare;
    return s;
}

Loop loopOf(const QList<LoopStep> &steps, int rounds, const QString &name)
{
    Loop l;
    l.name = name;
    l.rounds = rounds;
    l.pause = 0;
    l.steps = steps;
    return l;
}

Outcome run(LoopRunner &runner, const Loop &loop, const QString &serial, int timeoutMs)
{
    Outcome o;
    o.started = runner.start(serial, loop, &o.error);
    if (!o.started)
        return o;
    o.finished = QTest::qWaitFor([&] { return !runner.isRunning(serial); }, timeoutMs);
    if (!o.finished)
        runner.stop(serial);
    const QJsonObject status = runner.status(serial);
    o.doing = status.value("doing").toString();
    for (const QJsonValue &v : status.value("results").toArray())
        o.results << v.toString();
    o.variables = runner.variables(serial);
    return o;
}
