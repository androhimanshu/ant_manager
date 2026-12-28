#pragma once

#include "Config.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>

#include <functional>

class QNetworkAccessManager;

// Sends messages to people's own phones through ntfy (https://ntfy.sh, or a server of their own),
// if they have turned it on.
class Notifier : public QObject
{
    Q_OBJECT
public:
    explicit Notifier(QObject *parent = nullptr);
    void configure(const Config::Notify &config) { m_config = config; }

    void loopEnded(const QString &loop, const QString &phone, bool ok, const QString &summary);
    void loopNotStarted(const QString &loop, const QString &phone, const QString &why);
    void personNeeded(const QString &serial, const QString &phone, const QString &loop);
    // Sends one with these settings. error is empty if the server took it.
    void test(const Config::Notify &config, QObject *context, std::function<void(const QString &error)> done);

    // Empty if messages can be sent with it.
    static QString problem(const Config::Notify &config);
    static QString newTopic();  // that nobody can guess
    void setRetryPause(int ms) { m_retryMs = ms; }

signals:
    void failed(const QString &message);  // for the log

private:
    struct Message { QString title, text, tag; int priority = 3; };
    void send(const Message &message);
    void post(const Config::Notify &config, const Message &message, int tries, QObject *context,
              std::function<void(const QString &error)> done);

    Config::Notify m_config;
    QNetworkAccessManager *m_net;
    QHash<QString, QElapsedTimer> m_reminded;  // by phone
    int m_retryMs = 20000;
};
