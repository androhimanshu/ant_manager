#include "Config.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

QString Config::path()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
           + "/ant_manager/config.json";
}

Config Config::load()
{
    Config c;
    QFile f(path());
    if (!f.open(QIODevice::ReadOnly))
        return c;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    c.host = o.value("host").toString(c.host);
    c.port = o.value("port").toInt(c.port);
    c.apiKey = o.value("api_key").toString(c.apiKey);
    c.cycleDelay = o.value("cycle_delay").toDouble(c.cycleDelay);
    c.pollInterval = qMax(1, o.value("poll_interval").toInt(c.pollInterval));
    c.sound = o.value("sound").toBool(c.sound);
    c.soundVolume = qBound(0, o.value("sound_volume").toInt(c.soundVolume), 100);
    const QJsonObject sounds = o.value("sounds").toObject();
    for (auto it = sounds.begin(); it != sounds.end(); ++it)
        c.sounds.insert(it.key(), it.value().toString());
    c.failurePictures = o.value("failure_pictures").toBool(c.failurePictures);
    c.autostartServer = o.value("autostart_server").toBool(c.autostartServer);
    c.liveTouch = o.value("live_touch").toBool(c.liveTouch);
    c.dragSteps = o.value("drag_steps").toBool(c.dragSteps);
    const QJsonObject v = o.value("screens").toObject();
    c.screens.live = v.value("live").toBool(c.screens.live);
    c.screens.touch = v.value("touch").toBool(c.screens.touch);
    c.screens.atOnce = v.value("at_once").toInt(c.screens.atOnce);
    for (const QJsonValue &serial : v.value("hidden").toArray())
        c.screens.hidden << serial.toString();
    const QJsonObject n = o.value("notify").toObject();
    c.notify.on = n.value("on").toBool(c.notify.on);
    c.notify.server = n.value("server").toString(c.notify.server);
    c.notify.topic = n.value("topic").toString();
    c.notify.failed = n.value("failed").toBool(c.notify.failed);
    c.notify.person = n.value("person").toBool(c.notify.person);
    c.notify.finished = n.value("finished").toBool(c.notify.finished);
    c.notify.reason = n.value("reason").toBool(c.notify.reason);
    return c;
}

bool Config::save() const
{
    QDir().mkpath(QFileInfo(path()).absolutePath());
    QFile f(path());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    QJsonObject chosen;
    for (auto it = sounds.begin(); it != sounds.end(); ++it)
        chosen[it.key()] = it.value();
    const QJsonObject n{{"on", notify.on}, {"server", notify.server}, {"topic", notify.topic}, {"failed", notify.failed},
                        {"person", notify.person}, {"finished", notify.finished}, {"reason", notify.reason}};
    const QJsonObject v{{"live", screens.live}, {"touch", screens.touch}, {"at_once", screens.atOnce},
                        {"hidden", QJsonArray::fromStringList(screens.hidden)}};
    const QJsonObject o{{"host", host},           {"port", port},
                        {"api_key", apiKey},      {"cycle_delay", cycleDelay},
                        {"poll_interval", pollInterval}, {"sound", sound},
                        {"autostart_server", autostartServer}, {"drag_steps", dragSteps}, {"live_touch", liveTouch},
                        {"failure_pictures", failurePictures}, {"sound_volume", soundVolume}, {"sounds", chosen},
                        {"notify", n}, {"screens", v}};
    f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);  // it has the API key and the topic
    f.write(QJsonDocument(o).toJson());
    return true;
}
