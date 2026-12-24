#pragma once

#include <QString>

// Settings in ~/.config/ant_manager/config.json
struct Config {
    QString host = "0.0.0.0";
    int port = 8765;
    QString apiKey;
    double cycleDelay = 3.0;
    int pollInterval = 4;
    bool sound = true;
    bool autostartServer = true;

    static QString path();
    static Config load();
    bool save() const;
};
