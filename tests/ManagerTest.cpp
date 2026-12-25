#include "ManagerTest.h"

#include "Fixture.h"
#include "IpHistory.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTcpServer>
#include <QTest>

static QString fakeFile(const QString &name) { return qEnvironmentVariable("ANT_FAKE_DIR") + '/' + name; }

void ManagerTest::initTestCase()
{
    m_manager.reset(new DeviceManager);
    m_runner.reset(new LoopRunner(m_manager.get()));
    m_server.reset(new ApiServer(m_manager.get(), m_runner.get()));
    m_manager->refresh();
    QCOMPARE(m_manager->snapshot().size(), 4);
    FakePhones::clear();
}

void ManagerTest::cleanupTestCase()
{
    m_server.reset();
    m_runner.reset();
    m_manager.reset();
}

void ManagerTest::airplaneMode()
{
    QCOMPARE(m_manager->get("FAKE1")->airplane, 0);
    QJsonObject r = m_manager->perform("FAKE1", "enable");
    QVERIFY2(r["ok"].toBool() && r["airplane"].toBool(), qPrintable(r["error"].toString()));
    QCOMPARE(m_manager->get("FAKE1")->airplane, 1);
    QCOMPARE(m_manager->get("FAKE2")->airplane, 0);
    r = m_manager->perform("FAKE1", "toggle");
    QVERIFY(r["ok"].toBool() && !r["airplane"].toBool());
    QCOMPARE(FakePhones::calls("FAKE1").filter("airplane"), QStringList({"airplane enable", "airplane disable"}));
}

void ManagerTest::cycle()
{
    FakePhones::clear();
    const QJsonObject r = m_manager->perform("FAKE1", "cycle", 0.5);
    QVERIFY(r["ok"].toBool() && !r["airplane"].toBool());
    QVERIFY(r["duration_ms"].toInt() >= 500);
    QCOMPARE(FakePhones::calls("FAKE1").filter("airplane"), QStringList({"airplane enable", "airplane disable"}));
}

// Some phones say that it worked, although nothing changed.
void ManagerTest::airplaneModeFails()
{
    QFile stuck(fakeFile("FAKE2.stuck"));
    QVERIFY(stuck.open(QIODevice::WriteOnly));
    const QJsonObject r = m_manager->perform("FAKE2", "enable");
    stuck.remove();
    QVERIFY(!r["ok"].toBool());
    QVERIFY(!r["error"].toString().isEmpty());
    QCOMPARE(m_manager->get("FAKE2")->airplane, 0);
}

void ManagerTest::allPhones()
{
    QJsonObject r = m_manager->performMany({}, "enable");
    QVERIFY(r["ok"].toBool());
    QCOMPARE(r["succeeded"].toInt(), 4);
    r = m_manager->performMany({"FAKE1", "FAKE3"}, "disable");
    QCOMPARE(r["total"].toInt(), 2);
    QCOMPARE(m_manager->get("FAKE3")->airplane, 0);
    QCOMPARE(m_manager->get("FAKE4")->airplane, 1);
    QVERIFY(m_manager->performMany({}, "disable")["ok"].toBool());
}

void ManagerTest::unknownPhone()
{
    QCOMPARE(m_manager->perform("NOBODY", "enable")["error"].toString(), QString("device not found"));
    QVERIFY(!m_manager->perform("FAKE1", "explode")["ok"].toBool());
}

void ManagerTest::ipHistory()
{
    QString error;
    QVERIFY(IpHistory::path().startsWith(qEnvironmentVariable("ANT_FAKE_DIR")));
    QVERIFY(IpHistory::clear(&error));
    QVERIFY(IpHistory::add("A", "Phone, \"one\"", "192.0.2.1", &error));
    QVERIFY(!IpHistory::add("A", "Phone, \"one\"", "192.0.2.1", &error));  // the same again
    QVERIFY(IpHistory::add("B", "Phone two", "192.0.2.1", &error));       // of another phone
    QVERIFY(IpHistory::add("A", "Phone, \"one\"", "192.0.2.2", &error));
    const auto list = IpHistory::entries();
    QCOMPARE(list.size(), 3);
    QCOMPARE(list[0].phone, QString("Phone, \"one\""));
    QCOMPARE(list[2].ip, QString("192.0.2.2"));
    QCOMPARE(QFileInfo(IpHistory::path()).permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
    QVERIFY(IpHistory::clear(&error));
    QVERIFY(IpHistory::entries().isEmpty() && !QFile::exists(IpHistory::path()));
}

// Each entry has a time of its own.
void ManagerTest::ipHistoryExpires()
{
    const QDateTime now = QDateTime::currentDateTime();
    QDir().mkpath(QFileInfo(IpHistory::path()).absolutePath());
    QFile f(IpHistory::path());
    QVERIFY(f.open(QIODevice::WriteOnly));
    for (const auto &[hours, ip] : {std::pair{37, QString("192.0.2.1")}, std::pair{35, QString("192.0.2.2")}})
        f.write(QString("%1,\"P\",\"S\",\"%2\"\n").arg(now.addSecs(-hours * 3600).toString("yyyy-MM-dd HH:mm:ss"), ip).toUtf8());
    f.close();
    const auto list = IpHistory::entries();
    QCOMPARE(list.size(), 1);
    QCOMPARE(list[0].ip, QString("192.0.2.2"));
    QString error;
    QVERIFY(IpHistory::clear(&error));
}

void ManagerTest::startServer(const QString &key)
{
    m_server->stop();
    QTcpServer free;
    QVERIFY(free.listen(QHostAddress::LocalHost));
    m_port = free.serverPort();
    free.close();
    QString error;
    QVERIFY2(m_server->start("127.0.0.1", m_port, key, &error), qPrintable(error));
}

QJsonObject ManagerTest::ask(const QString &path, int *code, const QByteArray &method, const QByteArray &key)
{
    QNetworkAccessManager net;
    QNetworkRequest request(QUrl(QString("http://127.0.0.1:%1%2").arg(m_port).arg(path)));
    if (!key.isEmpty())
        request.setRawHeader("X-API-Key", key);
    QNetworkReply *reply = net.sendCustomRequest(request, method);
    if (!QTest::qWaitFor([&] { return reply->isFinished(); }, 20000))
        reply->abort();
    *code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    return QJsonDocument::fromJson(reply->readAll()).object();
}

void ManagerTest::apiNeedsKey()
{
    startServer("secret");
    int code = 0;
    ask("/api/devices", &code, "GET", "");
    QCOMPARE(code, 401);
    ask("/api/devices", &code, "GET", "wrong");
    QCOMPARE(code, 401);
    ask("/api/devices/FAKE1/enable", &code, "POST", "wrong");
    QCOMPARE(code, 401);
    QCOMPARE(m_manager->get("FAKE1")->airplane, 0);
    QCOMPARE(ask("/api/devices", &code)["devices"].toArray().size(), 4);
    QCOMPARE(code, 200);
}

void ManagerTest::apiPhones()
{
    int code = 0;
    QVERIFY(ask("/api/devices/FAKE1/enable", &code, "POST")["airplane"].toBool());
    QCOMPARE(code, 200);
    QCOMPARE(m_manager->get("FAKE1")->airplane, 1);
    ask("/api/devices/FAKE1/disable", &code, "POST");
    ask("/api/devices/NOBODY/enable", &code, "POST");
    QCOMPARE(code, 404);
    ask("/api/nonsense", &code);
    QCOMPARE(code, 404);
    ask("/api/devices/FAKE1/enable", &code, "DELETE");
    QCOMPARE(code, 400);
    QCOMPARE(ask("/api/devices/FAKE1/find?text=balance", &code)["elements"].toArray().size(), 1);
}

void ManagerTest::apiLoops()
{
    QString error;
    QVERIFY(LoopStore::save(loopOf({step("swipe"), step("wait")}, 1, "By API"), &error));
    int code = 0;
    ask("/api/devices/FAKE1/loop/start?name=Missing", &code, "POST");
    QCOMPARE(code, 404);
    ask("/api/devices/FAKE1/loop/start?name=By+API&rounds=2", &code, "POST");
    QCOMPARE(code, 202);
    ask("/api/devices/FAKE1/loop/start?name=By%20API", &code, "POST");
    QCOMPARE(code, 409);  // one at a time
    ask("/api/devices/FAKE1/loop/stop", &code, "POST");
    QCOMPARE(code, 202);
    QTRY_VERIFY_WITH_TIMEOUT(!m_runner->isRunning("FAKE1"), 10000);
    QVERIFY(ask("/api/devices/FAKE1/loop", &code)["status"].toObject()["stopped"].toBool());
    LoopStore::remove("By API");
}

// Any website could send requests then, so what is private is off.
void ManagerTest::apiWithoutKey()
{
    startServer({});
    int code = 0;
    ask("/api/devices", &code, "GET", "");
    QCOMPARE(code, 200);
    for (const QString path : {"/api/devices/FAKE1/url", "/api/devices/FAKE1/loop", "/api/devices/FAKE1/list", "/api/loops"}) {
        ask(path, &code, "GET", "");
        QCOMPARE(code, 403);
    }
    m_server->stop();
}
