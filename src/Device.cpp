#include "Device.h"

#include <QJsonValue>

QString Device::title() const
{
    QString maker = manufacturer;
    if (!maker.isEmpty())
        maker[0] = maker[0].toUpper();
    // Some phones already put the brand in the model ("motorola edge 50 fusion").
    if (model.startsWith(manufacturer, Qt::CaseInsensitive))
        maker.clear();
    QString name = (maker + ' ' + model).trimmed();
    return name.isEmpty() ? serial : name;
}

QJsonObject Page::toJson() const
{
    return QJsonObject{
        {"running", known},
        {"foreground", foreground},
        {"url", url.isEmpty() ? QJsonValue() : QJsonValue(url)},
        {"title", title},
        {"incognito", incognito},
    };
}

QJsonObject Device::toJson() const
{
    auto opt = [](int v) { return v < 0 ? QJsonValue() : QJsonValue(v); };
    return QJsonObject{
        {"serial", serial},
        {"title", title()},
        {"state", state},
        {"online", online()},
        {"transport", transport},
        {"manufacturer", manufacturer},
        {"model", model},
        {"android", android},
        {"sdk", sdk},
        {"battery", opt(battery)},
        {"charging", charging},
        {"airplane", airplane < 0 ? QJsonValue() : QJsonValue(airplane == 1)},
        {"busy", busy},
        {"public_ip", publicIp.isEmpty() ? QJsonValue() : QJsonValue(publicIp)},
        {"public_ip_checking", ipChecking},
        {"public_ip_error", ipError.isEmpty() ? QJsonValue() : QJsonValue(ipError)},
        {"last_action", lastAction},
        {"last_ok", lastOk < 0 ? QJsonValue() : QJsonValue(lastOk == 1)},
        {"last_message", lastMessage},
        {"actions_ok", actionsOk},
        {"actions_failed", actionsFailed},
    };
}
