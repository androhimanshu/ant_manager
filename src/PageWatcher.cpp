#include "PageWatcher.h"

#include "Adb.h"
#include "DeviceManager.h"

#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTcpSocket>
#include <QTimer>

#include <functional>

static const QString kSocket = QStringLiteral("localabstract:org.chromium.chrome_page");
static constexpr int kRetryMs = 2000;
// Chromium sends something at least every 10 s, unless Android has paused it
// in the background.
static constexpr int kSilenceMs = 25000;
static constexpr int kMaxLine = 1 << 20;

// The connection to one phone. Deleting it cancels everything in progress.
struct PageWatcher::Link : QObject {
    QString serial;
    quint16 port = 0;
    bool ownsForward = false;
    bool foreground = false;
    QTcpSocket *socket = nullptr;
    QTimer retry, silence;
    QByteArray buffer;
};

// Runs adb without blocking. Calls done with its output, or an empty string.
static void runAdb(QObject *owner, const QStringList &args, std::function<void(const QString &)> done)
{
    auto *p = new QProcess(owner);
    QObject::connect(p, &QProcess::finished, owner, [p, done](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        done(code == 0 && status == QProcess::NormalExit ? QString::fromUtf8(p->readAllStandardOutput()) : QString());
    });
    QObject::connect(p, &QProcess::errorOccurred, owner, [p, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;  // finished() follows
        p->deleteLater();
        done({});
    });
    QTimer::singleShot(10000, p, &QProcess::kill);
    p->start(Adb::path(), args);
}

PageWatcher::PageWatcher(DeviceManager *manager, QObject *parent) : QObject(parent), m_manager(manager)
{
    // Queued, because setPage() emits this too, and setDevices() may delete the
    // link that is calling it.
    connect(manager, &DeviceManager::devicesChanged, this, &PageWatcher::setDevices, Qt::QueuedConnection);
}

PageWatcher::~PageWatcher()
{
    for (Link *link : std::as_const(m_links)) {
        if (link->ownsForward)
            QProcess::startDetached(Adb::path(), {"-s", link->serial, "forward", "--remove",
                                                  QString("tcp:%1").arg(link->port)});
        delete link;
    }
}

void PageWatcher::setDevices(const DeviceList &devices)
{
    QSet<QString> online;
    for (const Device &d : devices)
        if (d.online())
            online.insert(d.serial);

    QStringList gone;
    for (auto it = m_links.begin(); it != m_links.end();) {
        if (online.contains(it.key())) {
            ++it;
            continue;
        }
        gone << it.key();
        delete it.value();  // adb drops the forward together with the phone
        it = m_links.erase(it);
    }
    for (const QString &serial : std::as_const(online)) {
        if (m_links.contains(serial))
            continue;
        auto *link = new Link;
        link->serial = serial;
        link->retry.setSingleShot(true);
        link->silence.setSingleShot(true);
        connect(&link->retry, &QTimer::timeout, link, [this, link] { link->port ? connectTo(link) : findPort(link); });
        connect(&link->silence, &QTimer::timeout, link, [link] {
            if (link->foreground && link->socket)
                link->socket->abort();
        });
        m_links.insert(serial, link);
        findPort(link);
    }
    for (const QString &serial : std::as_const(gone))
        m_manager->setPage(serial, {});
}

// Reuses a forward that is left over or belongs to another copy of the app.
void PageWatcher::findPort(Link *link)
{
    runAdb(link, {"forward", "--list"}, [this, link](const QString &out) {
        for (const QString &line : out.split('\n')) {
            const QStringList f = line.simplified().split(' ');
            if (f.size() == 3 && f[0] == link->serial && f[1].startsWith("tcp:") && f[2] == kSocket) {
                link->port = f[1].mid(4).toUShort();
                link->ownsForward = false;
                return connectTo(link);
            }
        }
        addForward(link);
    });
}

void PageWatcher::addForward(Link *link)
{
    runAdb(link, {"-s", link->serial, "forward", "tcp:0", kSocket}, [this, link](const QString &out) {
        link->port = out.trimmed().toUShort();
        link->ownsForward = link->port != 0;
        link->port ? connectTo(link) : retryLater(link);
    });
}

void PageWatcher::connectTo(Link *link)
{
    link->buffer.clear();
    link->foreground = false;
    auto *s = link->socket = new QTcpSocket(link);
    connect(s, &QTcpSocket::readyRead, link, [this, link, s] {
        link->silence.start(kSilenceMs);
        link->buffer += s->readAll();
        qsizetype end;
        while ((end = link->buffer.indexOf('\n')) >= 0) {
            const QByteArray line = link->buffer.left(end);
            link->buffer.remove(0, end + 1);
            if (!line.isEmpty())
                onLine(link, line);
        }
        if (link->buffer.size() > kMaxLine)
            s->abort();
    });
    // Reached when Chromium closes, when it is not running, and on errors.
    connect(s, &QTcpSocket::stateChanged, link, [this, link, s](QAbstractSocket::SocketState state) {
        if (state != QAbstractSocket::UnconnectedState || link->socket != s)
            return;
        link->socket = nullptr;
        s->deleteLater();
        if (s->error() == QAbstractSocket::ConnectionRefusedError)
            link->port = 0;  // the forward is gone
        retryLater(link);
        m_manager->setPage(link->serial, {});
    });
    s->connectToHost(QHostAddress::LocalHost, link->port);
}

void PageWatcher::retryLater(Link *link)
{
    link->silence.stop();
    link->retry.start(kRetryMs);
}

void PageWatcher::onLine(Link *link, const QByteArray &line)
{
    const QJsonObject o = QJsonDocument::fromJson(line).object();
    if (!o.contains("url"))
        return;
    Page page;
    page.known = true;
    page.foreground = link->foreground = o.value("foreground").toBool();
    page.url = o.value("url").toString();
    page.title = o.value("title").toString();
    page.incognito = o.value("incognito").toBool();
    page.tab = o.value("tab").toInt(-1);
    m_manager->setPage(link->serial, page);
}
