#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QThreadPool>

class DeviceManager;
class LoopRunner;
class QTimer;
struct Page;
class QTcpServer;
class QTcpSocket;

// Minimal HTTP/1.1 JSON API on QTcpServer (one request per connection).
// Long-running actions run on a thread pool; the reply is written back on
// the GUI thread when they finish.
class ApiServer : public QObject
{
    Q_OBJECT
public:
    ApiServer(DeviceManager *manager, LoopRunner *runner, QObject *parent = nullptr);
    ~ApiServer() override;

    bool start(const QString &host, quint16 port, const QString &apiKey, QString *error);
    void stop();
    bool isRunning() const;
    QString url() const;

    static QString lanIp();

signals:
    void requestHandled(const QString &client, const QString &method, const QString &path, int code);

private:
    void onNewConnection();
    void onReadyRead(QTcpSocket *sock);
    void handle(QTcpSocket *sock, const QString &method, const QString &target,
                const QHash<QByteArray, QByteArray> &headers, const QByteArray &body);
    void startStream(QTcpSocket *sock, const QString &serial, const QString &path);
    void sendPage(const QString &serial, const Page &page);
    void writeStream(QTcpSocket *sock, const QByteArray &data);
    void reply(QPointer<QTcpSocket> sock, int code, const QJsonObject &body, const QString &method,
               const QString &path);

    DeviceManager *m_manager;
    LoopRunner *m_runner;
    QTcpServer *m_server = nullptr;
    QString m_host, m_apiKey;
    quint16 m_port = 0;
    QHash<QTcpSocket *, QByteArray> m_buffers;
    QHash<QTcpSocket *, QString> m_streams;  // open URL streams, with the serial they want or empty
    QTimer *m_keepAlive;
    QThreadPool m_pool;
};
