#pragma once

#include "../Config.h"
#include "../Device.h"
#include "../Sound.h"

#include <QJsonObject>
#include <QHash>
#include <QMainWindow>
#include <QPointer>
#include <QSet>

class ApiServer;
class DeviceManager;
class IpHistoryDialog;
class RunHistoryDialog;
class ScheduleDialog;
class LoopRunner;
class LoopsDialog;
class NetworkView;
class Notifier;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTextBrowser;
class QTimer;
class ScreensDialog;
class TouchDialog;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    MainWindow(DeviceManager *manager, ApiServer *server, LoopRunner *runner, Notifier *notifier, QWidget *parent = nullptr);
    void loopNotStarted() { beep(Sound::LoopFailed); }  // by the schedule

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    void build();
    void render(const DeviceList &devices);
    void log(const QString &level, const QString &message);
    void onAction(const QJsonObject &r);
    void onBatch(const QJsonObject &r);
    void beep(Sound::Event event);
    void startServer();
    void stopServer();
    void updateServerUi();
    void connectWifi();
    void showApiHelp();
    void openSettings();
    void openLoops(const QString &serial);
    void showLoopMenu(const QString &serial, const QPoint &position);
    void runLoopOnPhones();
    // rounds: -1 = as saved. Returns false if it didn't start on every phone.
    bool startLoop(const QString &name, const QStringList &serials, int rounds = -1);
    void openScreens();
    void openTouch(const QString &serial);
    void onTouch(const QJsonObject &r);
    void toast(const QString &text, int ms = 2500, const QString &color = QString());

    Config m_cfg;
    DeviceManager *m_manager;
    ApiServer *m_server;
    LoopRunner *m_runner;
    Notifier *m_notifier;
    QPointer<LoopsDialog> m_loops;
    QPointer<IpHistoryDialog> m_ipHistory;
    QPointer<RunHistoryDialog> m_runHistory;
    QPointer<ScheduleDialog> m_schedule;
    QPointer<ScreensDialog> m_screens;
    int m_requests = 0;

    QTimer *m_timer;
    QTimer *m_renderTimer;     // merges bursts of changes into one redraw
    DeviceList m_latest;
    QSet<QString> m_online;    // at the last redraw
    bool m_scanned = false;
    QLabel *m_summary, *m_serverLine, *m_requestLine, *m_empty;
    QPushButton *m_copy, *m_serverBtn, *m_stopLoops;
    QString m_lastLoop;
    QLineEdit *m_addr;
    QCheckBox *m_soundBox;
    NetworkView *m_network;
    QHash<QString, QPointer<TouchDialog>> m_touch;  // open touch windows
    QTextBrowser *m_display;
};
