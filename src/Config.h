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
    bool liveTouch = true;           // the mouse touches the phone in the live screen
    bool dragSteps = true;           // to rearrange them in the LOOPS window

    // Messages to people's own phones: see Notifier.
    struct Notify {
        bool on = false;
        QString server = "https://ntfy.sh", topic;
        bool failed = true, person = true, finished = false;  // when
        bool reason = false;  // include why, which can have texts of the page
    } notify;

    static QString path();
    static Config load();
    bool save() const;
};
