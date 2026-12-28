#include "NotifierTest.h"

#include "Fixture.h"
#include "ui/NotifyDialog.h"
#include "ui/SettingsDialog.h"
#include "ui/Theme.h"

#include <QCheckBox>
#include <QFile>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QSslSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

void NotifierTest::init()
{
    m_got.clear();
    m_answers.clear();
    m_server.reset(new QTcpServer);
    QVERIFY(m_server->listen(QHostAddress::LocalHost));
    connect(m_server.get(), &QTcpServer::newConnection, this, [this] {
        QTcpSocket *s = m_server->nextPendingConnection();
        auto data = std::make_shared<QByteArray>();
        connect(s, &QTcpSocket::readyRead, this, [this, s, data] {
            *data += s->readAll();
            const qsizetype body = data->indexOf("\r\n\r\n") + 4;
            const QJsonObject o = body < 4 ? QJsonObject() : QJsonDocument::fromJson(data->mid(body)).object();
            if (o.isEmpty())
                return;
            m_got << o;
            const int code = m_answers.isEmpty() ? 200 : m_answers.takeFirst();
            s->write("HTTP/1.1 " + QByteArray::number(code) + " X\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}");
            s->disconnectFromHost();
        });
    });
    m_config = {};
    m_config.on = true;
    m_config.server = QString("http://127.0.0.1:%1").arg(m_server->serverPort());
    m_config.topic = "my-topic";
    m_notifier.reset(new Notifier);
    m_notifier->setRetryPause(50);
    m_notifier->configure(m_config);
}

void NotifierTest::cleanup()
{
    m_notifier.reset();
    m_server.reset();
}

void NotifierTest::off()
{
    QVERIFY(QSslSocket::supportsSsl());  // for ntfy.sh
    QVERIFY(!Config().notify.on);
    m_config.on = false;
    m_notifier->configure(m_config);
    m_notifier->loopEnded("A", "Phone", false, "why");
    QTest::qWait(200);
    QCOMPARE(m_got.size(), 0);
}

void NotifierTest::loops()
{
    m_notifier->loopEnded("Größe \"x\"", "Phone 1", false, "Failed in step 2");
    QTRY_COMPARE(m_got.size(), 1);
    QCOMPARE(m_got[0]["topic"].toString(), QString("my-topic"));
    QCOMPARE(m_got[0]["title"].toString(), QString("Loop \"Größe \"x\"\" failed"));
    QCOMPARE(m_got[0]["message"].toString(), QString("Phone 1"));  // without the reason
    m_notifier->loopEnded("A", "Phone 1", true, "Finished");       // not wanted
    m_notifier->loopNotStarted("A", {}, "no phone is connected");
    QTRY_COMPARE(m_got.size(), 2);
    QCOMPARE(m_got[1]["title"].toString(), QString("Loop \"A\" did not start"));
    m_config.finished = true;
    m_config.failed = false;
    m_notifier->configure(m_config);
    m_notifier->loopEnded("A", "Phone 1", false, "");
    m_notifier->loopEnded("A", "Phone 1", true, "");
    QTRY_COMPARE(m_got.size(), 3);
    QTest::qWait(100);
    QCOMPARE(m_got.size(), 3);
    QCOMPARE(m_got[2]["title"].toString(), QString("Loop \"A\" finished"));
}

void NotifierTest::withReason()
{
    m_config.reason = true;
    m_notifier->configure(m_config);
    m_notifier->loopEnded("A", "Phone 1", false, "Failed in step 2");
    QTRY_COMPARE(m_got.size(), 1);
    QCOMPARE(m_got[0]["message"].toString(), QString("Phone 1\nFailed in step 2"));
}

// The loop asks again every minute.
void NotifierTest::captchaOnce()
{
    m_notifier->personNeeded("FAKE1", "Phone 1", "A");
    m_notifier->personNeeded("FAKE1", "Phone 1", "A");
    m_notifier->personNeeded("FAKE2", "Phone 2", "A");
    QTRY_COMPARE(m_got.size(), 2);
    QTest::qWait(100);
    QCOMPARE(m_got.size(), 2);
}

void NotifierTest::retries()
{
    QSignalSpy failed(m_notifier.get(), &Notifier::failed);
    m_answers = {500, 429, 200};
    m_notifier->loopEnded("A", "Phone 1", false, "");
    QTRY_COMPARE(m_got.size(), 3);
    QTest::qWait(150);
    QCOMPARE(m_got.size(), 3);
    QCOMPARE(failed.size(), 0);
}

void NotifierTest::refused()
{
    QSignalSpy failed(m_notifier.get(), &Notifier::failed);
    m_answers = {403};
    m_notifier->loopEnded("A", "Phone 1", false, "");
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(m_got.size(), 1);
    QVERIFY(failed[0][0].toString().contains("403") && !failed[0][0].toString().contains("my-topic"));
}

void NotifierTest::noServer()
{
    QSignalSpy failed(m_notifier.get(), &Notifier::failed);
    m_server->close();
    m_notifier->loopEnded("A", "Phone 1", false, "");
    QTRY_COMPARE(failed.size(), 1);
    QCOMPARE(failed[0][0].toString(), QString("Notification not sent: could not reach 127.0.0.1"));
}

void NotifierTest::settings()
{
    QVERIFY(Notifier::problem(m_config).isEmpty());
    for (const char *topic : {"", "a b", "a/b", "ä"}) {
        m_config.topic = topic;
        QVERIFY2(!Notifier::problem(m_config).isEmpty(), topic);
    }
    m_config.topic = Notifier::newTopic();
    QVERIFY(Notifier::problem(m_config).isEmpty() && m_config.topic != Notifier::newTopic());
    for (const char *server : {"", "ntfy.sh", "ftp://ntfy.sh", "https://"}) {
        m_config.server = server;
        QVERIFY2(!Notifier::problem(m_config).isEmpty(), server);
    }
    const Config before = Config::load();
    Config c = before;
    c.notify = {true, "https://own.example", "abc", false, false, true, true};
    QVERIFY(c.save());
    const Config::Notify n = Config::load().notify;
    QVERIFY(n.on && !n.failed && !n.person && n.finished && n.reason);
    QCOMPARE(n.server + n.topic, QString("https://own.exampleabc"));
    QVERIFY(!(QFile::permissions(Config::path()) & (QFile::ReadGroup | QFile::ReadOther)));
    QVERIFY(before.save());
}

// What the runner tells: not about tests of a step, or loops that were stopped.
void NotifierTest::runs()
{
    DeviceManager manager;
    LoopRunner runner(&manager);
    manager.refresh();
    QSignalSpy ended(&runner, &LoopRunner::runEnded);
    run(runner, loopOf({step("swipe")}));
    QTRY_COMPARE(ended.size(), 1);
    QCOMPARE(ended[0][0].toString(), QString("test"));
    QVERIFY(ended[0][2].toBool());
    run(runner, loopOf({step("tap", "Missing")}));
    QTRY_COMPARE(ended.size(), 2);
    QVERIFY(!ended[1][2].toBool() && ended[1][3].toString().contains("Missing"));
    QString error;
    QVERIFY(runner.start("FAKE1", loopOf({step("swipe")}), &error, {}, true));
    QTRY_VERIFY_WITH_TIMEOUT(!runner.isRunning("FAKE1"), 10000);
    run(runner, loopOf({step("stop")}));
    QTest::qWait(100);
    QCOMPARE(ended.size(), 2);
}

void NotifierTest::window()
{
    m_config.on = false;
    m_config.topic.clear();
    NotifyDialog dlg(m_config, m_notifier.get());
    dlg.setStyleSheet(Theme::styleSheet());
    dlg.show();
    const auto button = [&](const QString &text) {
        for (QPushButton *b : dlg.findChildren<QPushButton *>())
            if (b->text() == text)
                return b;
        qFatal("There is no button %s", qPrintable(text));
    };
    QVERIFY(dlg.config().topic.startsWith("ant-"));
    button("SEND A TEST")->click();
    QTRY_COMPARE(m_got.size(), 1);
    QCOMPARE(m_got[0]["topic"].toString(), dlg.config().topic);
    QTRY_VERIFY(button("SEND A TEST")->isEnabled());
    const QString shots = qEnvironmentVariable("ANT_SHOTS");
    if (!shots.isEmpty()) {
        dlg.grab().save(shots + "/notify.png");
        SettingsDialog s(Config(), m_notifier.get());
        s.setStyleSheet(Theme::styleSheet());
        s.show();
        s.grab().save(shots + "/settings.png");
    }
    dlg.findChildren<QCheckBox *>()[0]->setChecked(true);
    QVERIFY(button("SAVE")->isEnabled());
    dlg.findChildren<QLineEdit *>()[0]->setText("not a topic");
    QVERIFY(!button("SAVE")->isEnabled() && !button("SEND A TEST")->isEnabled());
}
