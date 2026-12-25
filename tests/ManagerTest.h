#pragma once

#include "ApiServer.h"
#include "DeviceManager.h"
#include "LoopRunner.h"

#include <QJsonObject>
#include <QObject>

#include <memory>

// Airplane mode, the IP history and the HTTP API, on simulated phones.
class ManagerTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void cleanupTestCase();

    void airplaneMode();
    void cycle();
    void airplaneModeFails();
    void allPhones();
    void unknownPhone();
    void ipHistory();
    void ipHistoryExpires();
    void apiNeedsKey();
    void apiPhones();
    void apiLoops();
    void apiWithoutKey();

private:
    QJsonObject ask(const QString &path, int *code, const QByteArray &method = "GET", const QByteArray &key = "secret");
    void startServer(const QString &key);

    std::unique_ptr<DeviceManager> m_manager;
    std::unique_ptr<LoopRunner> m_runner;
    std::unique_ptr<ApiServer> m_server;
    quint16 m_port = 0;
};
