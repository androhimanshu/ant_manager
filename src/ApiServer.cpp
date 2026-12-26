#include "ApiServer.h"

#include "Adb.h"
#include "DeviceManager.h"
#include "LoopRunner.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>
#include <QUrl>
#include <QUrlQuery>

#include <functional>

static QJsonObject endpoints()
{
    return QJsonObject{
        {"GET  /api/health", "Server status"},
        {"GET  /api/devices", "List phones, airplane state, public IP"},
        {"POST /api/devices/{serial}/{toggle|enable|disable|cycle}",
         "Act on one phone. ?delay=sec for cycle, ?ip=1 to wait for the new public IP, ?async=1"},
        {"GET  /api/devices/{serial}/ip", "Check the phone's public IP now"},
        {"GET  /api/devices/{serial}/url", "The page open in Chromium. Needs an API key"},
        {"GET  /api/urls/stream", "Sends every page change as it happens (?serial=S). Needs an API key"},
        {"GET  /api/loops", "List the saved loops. Needs an API key"},
        {"GET  /api/devices/{serial}/loop", "How the loop on this phone is doing. Needs an API key"},
        {"POST /api/devices/{serial}/loop/start?name=N", "Run a saved loop (&rounds=R, 0 = until stopped). Needs an API key"},
        {"POST /api/devices/{serial}/loop/stop", "Stop it after the current step. Needs an API key"},
        {"GET  /api/devices/{serial}/{list|find|at|tabs}",
         "What is on Chromium's screen. list: ?all=1. find: ?text=T&index=N. at: ?x=X&y=Y. tabs: the open tabs. Needs an API key"},
        {"POST /api/devices/{serial}/{tap|swipe|type|tab|close_tab}",
         "Touch Chromium. tap: ?text=T&index=N or ?x=X&y=Y. swipe: ?direction=up|down. type: ?text=T. tab: ?text=T&index=N, ?number=N or ?id=I. close_tab: like tab. Needs an API key"},
        {"POST /api/all/{toggle|enable|disable|cycle}", "Act on all online phones in parallel (?serials=A,B)"},
        {"POST /api/connect?address=ip:port", "adb connect a Wi-Fi phone"},
        {"POST /api/disconnect?address=ip:port", "adb disconnect a Wi-Fi phone"},
    };
}

static const char *statusText(int code)
{
    switch (code) {
    case 200: return "OK";
    case 202: return "Accepted";
    case 204: return "No Content";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 409: return "Conflict";
    case 413: return "Payload Too Large";
    default: return "Internal Server Error";
    }
}

static bool constantTimeEquals(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size())
        return false;
    unsigned char diff = 0;
    for (int i = 0; i < a.size(); ++i)
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}

ApiServer::ApiServer(DeviceManager *manager, LoopRunner *runner, QObject *parent)
    : QObject(parent), m_manager(manager), m_runner(runner)
{
    m_pool.setMaxThreadCount(64);
    connect(manager, &DeviceManager::pageChanged, this, &ApiServer::sendPage);
    m_keepAlive = new QTimer(this);  // finds clients that vanished
    m_keepAlive->setInterval(15000);
    connect(m_keepAlive, &QTimer::timeout, this, [this] {
        for (QTcpSocket *s : m_streams.keys())
            writeStream(s, ": still here\n\n");
    });
}

ApiServer::~ApiServer()
{
    stop();
    m_pool.waitForDone(1500);
}

bool ApiServer::start(const QString &host, quint16 port, const QString &apiKey, QString *error)
{
    stop();
    m_server = new QTcpServer(this);
    const QHostAddress addr = (host.isEmpty() || host == "0.0.0.0") ? QHostAddress(QHostAddress::AnyIPv4)
                                                                    : QHostAddress(host);
    if (!m_server->listen(addr, port)) {
        if (error)
            *error = m_server->errorString();
        delete m_server;
        m_server = nullptr;
        return false;
    }
    m_host = host;
    m_port = port;
    m_apiKey = apiKey;
    connect(m_server, &QTcpServer::newConnection, this, &ApiServer::onNewConnection);
    return true;
}

void ApiServer::stop()
{
    if (!m_server)
        return;
    // The new server may have a different key, so don't keep old clients.
    for (QTcpSocket *s : m_streams.keys())
        s->disconnectFromHost();
    m_server->close();
    m_server->deleteLater();
    m_server = nullptr;
}

bool ApiServer::isRunning() const { return m_server && m_server->isListening(); }

QString ApiServer::lanIp()
{
    // "Connecting" a UDP socket sends nothing but picks the outgoing interface.
    QUdpSocket s;
    s.connectToHost(QHostAddress("10.255.255.255"), 1);
    if (s.waitForConnected(300) && !s.localAddress().isNull())
        return s.localAddress().toString();
    return "127.0.0.1";
}

QString ApiServer::url() const
{
    const QString h = (m_host.isEmpty() || m_host == "0.0.0.0") ? lanIp() : m_host;
    return QString("http://%1:%2").arg(h).arg(m_port);
}

void ApiServer::onNewConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket *sock = m_server->nextPendingConnection();
        m_buffers.insert(sock, {});
        connect(sock, &QTcpSocket::readyRead, this, [this, sock] { onReadyRead(sock); });
        connect(sock, &QTcpSocket::disconnected, this, [this, sock] {
            m_buffers.remove(sock);
            m_streams.remove(sock);
            sock->deleteLater();
        });
    }
}

void ApiServer::onReadyRead(QTcpSocket *sock)
{
    auto it = m_buffers.find(sock);
    if (it == m_buffers.end())
        return;  // request already taken
    QByteArray &buf = *it;
    buf += sock->readAll();
    if (buf.size() > 1 << 20) {
        m_buffers.remove(sock);
        reply(sock, 413, {{"ok", false}, {"error", "request too large"}}, "?", "?");
        return;
    }
    const int headerEnd = buf.indexOf("\r\n\r\n");
    if (headerEnd < 0)
        return;

    const QList<QByteArray> lines = buf.left(headerEnd).split('\n');
    const QList<QByteArray> requestLine = lines.value(0).trimmed().split(' ');
    QHash<QByteArray, QByteArray> headers;
    for (int i = 1; i < lines.size(); ++i) {
        const int c = lines[i].indexOf(':');
        if (c > 0)
            headers.insert(lines[i].left(c).trimmed().toLower(), lines[i].mid(c + 1).trimmed());
    }
    const int length = headers.value("content-length").toInt();
    if (buf.size() < headerEnd + 4 + length)
        return;  // wait for the body

    const QByteArray body = buf.mid(headerEnd + 4, length);
    m_buffers.remove(sock);
    if (requestLine.size() < 2) {
        reply(sock, 400, {{"ok", false}, {"error", "bad request"}}, "?", "?");
        return;
    }
    handle(sock, QString::fromLatin1(requestLine[0]).toUpper(), QString::fromUtf8(requestLine[1]),
           headers, body);
}

void ApiServer::reply(QPointer<QTcpSocket> sock, int code, const QJsonObject &body,
                      const QString &method, const QString &path)
{
    if (!sock)
        return;
    const QByteArray data = body.isEmpty() ? QByteArray()
                                           : QJsonDocument(body).toJson(QJsonDocument::Indented);
    QByteArray head = QString("HTTP/1.1 %1 %2\r\n").arg(code).arg(statusText(code)).toLatin1();
    head += "Server: AntManager/" APP_VERSION "\r\n"
            "Content-Type: application/json\r\n"
            "Access-Control-Allow-Origin: *\r\n"
            "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
            "Access-Control-Allow-Headers: Content-Type, X-API-Key\r\n"
            "Connection: close\r\n";
    head += "Content-Length: " + QByteArray::number(data.size()) + "\r\n\r\n";
    const QString client = sock->peerAddress().toString().remove("::ffff:");
    sock->write(head + data);
    sock->disconnectFromHost();  // flushes the reply first
    if (method != "OPTIONS")
        emit requestHandled(client, method, path, code);
}

// ------------------------------------------------------------- URL stream
static QByteArray pageEvent(const QString &serial, const Page &page)
{
    QJsonObject o = page.toJson();
    o["serial"] = serial;
    return "data: " + QJsonDocument(o).toJson(QJsonDocument::Compact) + "\n\n";
}

// Server-sent events: the current page of each phone, then every change.
void ApiServer::startStream(QTcpSocket *sock, const QString &serial, const QString &path)
{
    m_streams.insert(sock, serial);
    QByteArray data = "HTTP/1.1 200 OK\r\n"
                      "Server: AntManager/" APP_VERSION "\r\n"
                      "Content-Type: text/event-stream\r\n"
                      "Cache-Control: no-store\r\n"
                      "Access-Control-Allow-Origin: *\r\n"
                      "Connection: close\r\n\r\n";
    for (const Device &d : m_manager->snapshot())
        if (serial.isEmpty() || d.serial == serial)
            data += pageEvent(d.serial, d.page);
    emit requestHandled(sock->peerAddress().toString().remove("::ffff:"), "GET", path, 200);
    writeStream(sock, data);
    if (!m_keepAlive->isActive())
        m_keepAlive->start();
}

void ApiServer::sendPage(const QString &serial, const Page &page)
{
    if (m_streams.isEmpty())
        return;
    const QByteArray data = pageEvent(serial, page);
    for (QTcpSocket *s : m_streams.keys())
        if (m_streams.value(s).isEmpty() || m_streams.value(s) == serial)
            writeStream(s, data);
}

void ApiServer::writeStream(QTcpSocket *sock, const QByteArray &data)
{
    if (sock->bytesToWrite() > 1 << 20)
        sock->abort();  // the client doesn't read
    else
        sock->write(data);
}

void ApiServer::handle(QTcpSocket *sockRaw, const QString &method, const QString &target,
                       const QHash<QByteArray, QByteArray> &headers, const QByteArray &body)
{
    QPointer<QTcpSocket> sock(sockRaw);
    const QUrl url("http://localhost" + target);
    const QString path = url.path();
    auto send = [this, sock, method, path](int code, const QJsonObject &o) {
        reply(sock, code, o, method, path);
    };

    if (method == "OPTIONS")
        return send(204, {});
    if (method != "GET" && method != "POST")
        return send(400, {{"ok", false}, {"error", "use GET or POST"}});

    // query string + optional JSON body, merged
    QHash<QString, QString> q;
    for (const auto &item : QUrlQuery(url).queryItems(QUrl::FullyDecoded))
        q.insert(item.first, item.second);
    if (!body.isEmpty()) {
        const QJsonObject jo = QJsonDocument::fromJson(body).object();
        for (auto it = jo.begin(); it != jo.end(); ++it)
            q.insert(it.key(), it.value().isString() ? it.value().toString()
                                                     : it.value().toVariant().toString());
    }

    if (!m_apiKey.isEmpty()) {
        QByteArray given = headers.value("x-api-key");
        if (given.isEmpty())
            given = q.value("key").toUtf8();
        if (!constantTimeEquals(given, m_apiKey.toUtf8()))
            return send(401, {{"ok", false}, {"error", "invalid or missing API key"}});
    }

    QStringList parts;
    for (const QString &p : path.split('/', Qt::SkipEmptyParts))
        parts << QUrl::fromPercentEncoding(p.toUtf8());

    auto truthy = [&](const QString &k) {
        const QString v = q.value(k).toLower();
        return v == "1" || v == "true" || v == "yes";
    };
    const double delay = q.contains("delay") ? q.value("delay").toDouble() : -1;
    const bool async = truthy("async");
    const QString src = "api:" + (sock ? sock->peerAddress().toString().remove("::ffff:") : QString());
    DeviceManager *m = m_manager;

    // Runs `work` on the pool, then replies on this (GUI) thread.
    auto later = [this, send](std::function<std::pair<int, QJsonObject>()> work) {
        m_pool.start([this, send, work] {
            auto [code, obj] = work();
            QMetaObject::invokeMethod(this, [send, code = code, obj = obj] { send(code, obj); },
                                      Qt::QueuedConnection);
        });
    };

    if (parts.isEmpty() || parts == QStringList{"api"})
        return send(200, {{"name", "Ant Manager"}, {"version", APP_VERSION}, {"endpoints", endpoints()}});

    if (parts == QStringList{"api", "health"})
        return send(200, {{"ok", true}, {"devices", int(m->snapshot().size())}});

    if (parts == QStringList{"api", "devices"}) {
        QJsonArray arr;
        for (const Device &d : m->snapshot()) {
            QJsonObject o = d.toJson();
            if (!m_apiKey.isEmpty())
                o["page"] = d.page.toJson();  // private, see below
            arr.append(o);
        }
        return send(200, {{"ok", true}, {"devices", arr}});
    }

    // Which pages are open is private, and any website can send requests here.
    const bool isUrl = parts.size() == 4 && parts[0] == "api" && parts[1] == "devices" && parts[3] == "url";
    if (isUrl || parts == QStringList{"api", "urls", "stream"}) {
        if (m_apiKey.isEmpty())
            return send(403, {{"ok", false}, {"error", "reading URLs needs an API key. Set one in Settings"}});
        if (!isUrl)
            return startStream(sockRaw, q.value("serial"), path);
        const auto d = m->get(parts[2]);
        if (!d)
            return send(404, {{"ok", false}, {"error", "device not found"}});
        QJsonObject o = d->page.toJson();
        o["ok"] = true;
        o["serial"] = d->serial;
        return send(200, o);
    }

    const bool isLoop = parts.size() >= 4 && parts[0] == "api" && parts[1] == "devices" && parts[3] == "loop";
    if (isLoop || parts == QStringList{"api", "loops"}) {
        // Loops touch the phone, and can contain typed text.
        if (m_apiKey.isEmpty())
            return send(403, {{"ok", false}, {"error", "loops need an API key. Set one in Settings"}});
        QString error;
        if (!isLoop) {
            QJsonArray arr;
            for (const QString &name : LoopStore::names()) {
                Loop loop;
                if (LoopStore::load(name, &loop, &error))
                    arr.append(loop.toJson());
            }
            return send(200, {{"ok", true}, {"loops", arr}});
        }
        const QString serial = parts[2], what = parts.value(4);
        if (!m->get(serial))
            return send(404, {{"ok", false}, {"error", "device not found"}});
        auto sendStatus = [&](int code) {
            send(code, {{"ok", true}, {"serial", serial}, {"status", m_runner->status(serial)}});
        };
        if (parts.size() == 4)
            return sendStatus(200);
        if (parts.size() == 5 && what == "stop") {
            if (!m_runner->stop(serial))
                return send(409, {{"ok", false}, {"error", "no loop is running on this phone"}});
            return sendStatus(202);
        }
        if (parts.size() == 5 && what == "start") {
            Loop loop;
            // Many programs send a space as "+".
            const QString name = q.value("name");
            if (!LoopStore::load(name, &loop, &error)
                && !LoopStore::load(QString(name).replace('+', ' '), &loop, &error))
                return send(404, {{"ok", false}, {"error", error}});
            if (q.contains("rounds")) {
                bool number = false;
                loop.rounds = q.value("rounds").toInt(&number);
                if (!number)
                    return send(400, {{"ok", false}, {"error", "rounds must be a number"}});
            }
            error = LoopStore::problem(loop);
            if (!error.isEmpty())
                return send(400, {{"ok", false}, {"error", error}});
            if (!m_runner->start(serial, loop, &error))
                return send(409, {{"ok", false}, {"error", error}});
            return sendStatus(202);
        }
    }

    if (parts.size() == 4 && parts[0] == "api" && parts[1] == "devices") {
        const QString serial = parts[2], action = parts[3];
        if (action == "ip") {
            return later([m, serial] {
                if (!m->get(serial))
                    m->refresh();
                auto d = m->get(serial);
                if (!d)
                    return std::pair<int, QJsonObject>{404, {{"ok", false}, {"error", "device not found"}}};
                const QString ip = m->checkPublicIp(serial, 0);
                QJsonObject o{{"ok", !ip.isEmpty()}, {"serial", serial},
                              {"public_ip", ip.isEmpty() ? QJsonValue() : QJsonValue(ip)}};
                if (ip.isEmpty())
                    o["error"] = d->airplane == 1 ? "airplane mode is on" : "no internet connection";
                return std::pair<int, QJsonObject>{200, o};
            });
        }
        if (Touch::kCommands.contains(action)) {
            // These can read and use pages where the phone is signed in, and
            // any website can send requests here (CORS), so a key is a must.
            if (m_apiKey.isEmpty())
                return send(403, {{"ok", false},
                                  {"error", "touch commands need an API key. Set one in Settings"}});
            return later([m, serial, action, q, src] {
                if (!m->get(serial))
                    m->refresh();
                int code = 500;
                const QJsonObject r = m->touch(serial, action, q, src, &code);
                return std::pair<int, QJsonObject>{code, r};
            });
        }
        if (DeviceManager::kActions.contains(action)) {
            const bool waitIp = truthy("ip");
            if (async) {
                m_pool.start([m, serial, action, delay, src] {
                    if (!m->get(serial))
                        m->refresh();
                    m->perform(serial, action, delay, true, src, false);
                });
                return send(202, {{"ok", true}, {"queued", true}, {"serial", serial}, {"action", action}});
            }
            return later([m, serial, action, delay, src, waitIp] {
                if (!m->get(serial))
                    m->refresh();
                QJsonObject r = m->perform(serial, action, delay, true, src, waitIp);
                const QString err = r.value("error").toString();
                const int code = r.value("ok").toBool() ? 200
                                 : err == "device not found" ? 404
                                 : err.startsWith("device is") ? 409 : 500;
                return std::pair<int, QJsonObject>{code, r};
            });
        }
    }

    if (parts.size() == 3 && parts[0] == "api" && parts[1] == "all" && DeviceManager::kActions.contains(parts[2])) {
        const QString action = parts[2];
        QStringList serials;
        for (const QString &s : q.value("serials").split(',', Qt::SkipEmptyParts))
            serials << s.trimmed();
        if (async) {
            m_pool.start([m, serials, action, delay, src] { m->performMany(serials, action, delay, src); });
            return send(202, {{"ok", true}, {"queued", true}, {"action", action}});
        }
        return later([m, serials, action, delay, src] {
            QJsonObject r = m->performMany(serials, action, delay, src);
            return std::pair<int, QJsonObject>{r.value("ok").toBool() ? 200 : 500, r};
        });
    }

    if (parts.size() == 2 && parts[0] == "api" && (parts[1] == "connect" || parts[1] == "disconnect")) {
        const QString address = q.value("address");
        if (address.isEmpty())
            return send(400, {{"ok", false}, {"error", "address is required"}});
        const bool isConnect = parts[1] == "connect";
        return later([m, address, isConnect] {
            QString msg;
            const bool ok = isConnect ? Adb::connectDevice(address, &msg) : Adb::disconnectDevice(address, &msg);
            m->refresh();
            return std::pair<int, QJsonObject>{ok ? 200 : 500, {{"ok", ok}, {"message", msg}}};
        });
    }

    send(404, {{"ok", false}, {"error", "not found"}, {"endpoints", endpoints()}});
}
