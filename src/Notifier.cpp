#include "Notifier.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>

static constexpr int kTimeoutMs = 15000;
static constexpr int kTries = 4;              // loops often fail when the internet is gone for a moment
static constexpr int kSameCaptchaMs = 90000;  // the loop asks again every minute

Notifier::Notifier(QObject *parent) : QObject(parent), m_net(new QNetworkAccessManager(this)) {}

QString Notifier::problem(const Config::Notify &c)
{
    const QUrl url(c.server, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || (url.scheme() != "https" && url.scheme() != "http"))
        return "The server must be an address such as https://ntfy.sh";
    static const QRegularExpression rx("\\A[-_A-Za-z0-9]{1,64}\\z");
    if (!rx.match(c.topic).hasMatch())
        return "The topic can have up to 64 letters, digits, - and _";
    return {};
}

QString Notifier::newTopic()
{
    // Without characters that look alike, as people may have to type it.
    static const QString letters = "abcdefghjkmnpqrstuvwxyz23456789";
    QString topic = "ant-";
    for (int i = 0; i < 16; ++i)
        topic += letters[QRandomGenerator::system()->bounded(int(letters.size()))];
    return topic;
}

void Notifier::loopEnded(const QString &loop, const QString &phone, bool ok, const QString &summary)
{
    if (ok ? !m_config.finished : !m_config.failed)
        return;
    QString text = phone;
    if (m_config.reason)
        text += "\n" + summary;
    send({QString("Loop \"%1\" %2").arg(loop, ok ? "finished" : "failed"), text, ok ? "white_check_mark" : "x", ok ? 3 : 4});
}

void Notifier::loopNotStarted(const QString &loop, const QString &phone, const QString &why)
{
    if (!m_config.failed)
        return;
    send({QString("Loop \"%1\" did not start").arg(loop), phone.isEmpty() ? why : phone + "\n" + why, "x", 4});
}

void Notifier::personNeeded(const QString &serial, const QString &phone, const QString &loop)
{
    QElapsedTimer &last = m_reminded[serial];
    const bool again = last.isValid() && last.elapsed() < kSameCaptchaMs;
    last.start();
    if (!m_config.person || again)
        return;
    send({"A loop needs you", QString("%1: \"%2\" waits for a CAPTCHA to be completed on the phone").arg(phone, loop), "raised_hand", 5});
}

void Notifier::send(const Message &message)
{
    if (!m_config.on || !problem(m_config).isEmpty())
        return;
    post(m_config, message, kTries, this, [this](const QString &error) {
        if (!error.isEmpty())
            emit failed("Notification not sent: " + error);
    });
}

void Notifier::test(const Config::Notify &config, QObject *context, std::function<void(const QString &)> done)
{
    post(config, {"Ant Manager", "Notifications work.", "tada", 3}, 1, context, done);
}

void Notifier::post(const Config::Notify &config, const Message &m, int tries, QObject *context,
                    std::function<void(const QString &)> done)
{
    QNetworkRequest request{QUrl(config.server)};
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setHeader(QNetworkRequest::UserAgentHeader, "AntManager");
    request.setTransferTimeout(kTimeoutMs);
    const QJsonObject body{{"topic", config.topic}, {"title", m.title.left(200)}, {"message", m.text.left(1000)},
                           {"tags", QJsonArray{m.tag}}, {"priority", m.priority}};
    QNetworkReply *reply = m_net->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [=, context = QPointer<QObject>(context)] {
        reply->deleteLater();
        if (!context)
            return;
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() == QNetworkReply::NoError)
            return done({});
        // It would refuse these again.
        const bool refused = code >= 400 && code < 500 && code != 429;
        if (tries > 1 && !refused) {
            QTimer::singleShot(m_retryMs, context, [=] { post(config, m, tries - 1, context, done); });
            return;
        }
        // Not Qt's text, which has the whole address.
        done(code == 429 ? QString("the server got too many messages from you, try again later")
             : code      ? QString("%1 answered with error %2").arg(request.url().host()).arg(code)
             : reply->error() == QNetworkReply::OperationCanceledError ? request.url().host() + " did not answer in time"
                         : QString("could not reach %1").arg(request.url().host()));
    });
}
