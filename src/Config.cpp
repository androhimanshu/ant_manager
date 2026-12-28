#include "Config.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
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
    c.dragSteps = o.value("drag_steps").toBool(c.dragSteps);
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
    const QJsonObject o{{"host", host},           {"port", port},
                        {"api_key", apiKey},      {"cycle_delay", cycleDelay},
                        {"poll_interval", pollInterval}, {"sound", sound},
                        {"autostart_server", autostartServer}, {"drag_steps", dragSteps},
                        {"failure_pictures", failurePictures}, {"sound_volume", soundVolume}, {"sounds", chosen}};
    f.write(QJsonDocument(o).toJson());
    return true;
}
