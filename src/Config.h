#pragma once

#include <QHash>
#include <QString>

// Settings in ~/.config/ant_manager/config.json
struct Config {
    QString host = "0.0.0.0";
    int port = 8765;
    QString apiKey;
    double cycleDelay = 3.0;
    int pollInterval = 4;
    bool sound = true;
    int soundVolume = 100;           // 0-100
    QHash<QString, QString> sounds;  // Sound::EventInfo::id -> sound, only if changed
    bool failurePictures = true;     // of the screen, when a loop fails
    bool autostartServer = true;

    static QString path();
    static Config load();
    bool save() const;
};
