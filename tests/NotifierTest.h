#pragma once

#include "DeviceManager.h"
#include "LoopRunner.h"
#include "Notifier.h"

#include <QJsonObject>
#include <QObject>
#include <QTcpServer>

#include <memory>



// Messages to people's phones, sent to a server of the test instead of ntfy.sh.
class NotifierTest : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void off();
    void loops();
    void withReason();
    void captchaOnce();
    void retries();
    void refused();
    void noServer();
    void settings();
    void runs();
    void window();

private:
    std::unique_ptr<QTcpServer> m_server;
    QList<QJsonObject> m_got;
    QList<int> m_answers;  // the codes of the next answers, otherwise 200
    Config::Notify m_config;
    std::unique_ptr<Notifier> m_notifier;
};
