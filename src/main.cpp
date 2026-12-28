// Ant Manager: toggle Android airplane mode over adb, from a dashboard or an HTTP API.
#include "ApiServer.h"
#include "Config.h"
#include "DeviceManager.h"
#include "LoopRunner.h"
#include "Notifier.h"
#include "PageWatcher.h"
#include "Scheduler.h"
#include "Sound.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDateTime>
#include <QFont>
#include <QJsonObject>
#include <QTimer>
#include <cstdio>
#include <memory>

static void out(const QString &level, const QString &msg)
{
    std::printf("%s [%s] %s\n", qPrintable(QDateTime::currentDateTime().toString("HH:mm:ss")),
                qPrintable(level), qPrintable(msg));
    std::fflush(stdout);
}

static void connectNotifier(Notifier &notifier, DeviceManager &manager, LoopRunner &runner, Scheduler &scheduler)
{
    QObject::connect(&runner, &LoopRunner::runEnded, &notifier, &Notifier::loopEnded);
    QObject::connect(&runner, &LoopRunner::personNeeded, &notifier, [&](const QString &serial) {
        const auto d = manager.get(serial);
        notifier.personNeeded(serial, d ? d->title() : serial, runner.status(serial).value("loop").toString());
    });
    QObject::connect(&notifier, &Notifier::failed, &manager, [&manager](const QString &m) { emit manager.logMessage("fault", m); });
    QObject::connect(&scheduler, &Scheduler::notStarted, &notifier, &Notifier::loopNotStarted);
}

static int runHeadless(QCoreApplication &app, Config cfg)
{
    DeviceManager manager;
    manager.setCycleDelay(cfg.cycleDelay);
    PageWatcher watcher(&manager);
    LoopRunner runner(&manager);
    runner.setFailurePictures(cfg.failurePictures);
    ApiServer server(&manager, &runner);
    Scheduler scheduler(&manager, &runner);
    Notifier notifier;
    notifier.configure(cfg.notify);
    connectNotifier(notifier, manager, runner, scheduler);
    Sound::configure(cfg.sounds, cfg.soundVolume);

    QObject::connect(&manager, &DeviceManager::logMessage, &app, [](const QString &l, const QString &m) { out(l, m); });
    QObject::connect(&manager, &DeviceManager::actionFinished, &app, [cfg](const QJsonObject &r) {
        const bool ok = r.value("ok").toBool();
        out(ok ? "ok" : "fault",
            QString("%1 %2 -> airplane %3 %4")
                .arg(r.value("serial").toString(), r.value("action").toString(),
                     r.value("airplane").isNull() ? "unknown" : r.value("airplane").toBool() ? "on" : "off",
                     r.value("error").toString()));
        if (cfg.sound && r.value("beep").toBool())
            Sound::play(ok ? Sound::ActionOk : Sound::ActionFailed);
    });
    QObject::connect(&manager, &DeviceManager::touchFinished, &app, [](const QJsonObject &r) {
        out(r.value("ok").toBool() ? "ok" : "fault",
            QString("%1 %2: %3").arg(r.value("serial").toString(), r.value("command").toString(),
                                     r.value(r.value("ok").toBool() ? "reply" : "error").toString()));
    });
    QObject::connect(&manager, &DeviceManager::batchFinished, &app, [cfg](const QJsonObject &r) {
        if (cfg.sound)
            Sound::play(r.value("ok").toBool() ? Sound::ActionOk : Sound::ActionFailed);
    });
    QObject::connect(&runner, &LoopRunner::finished, &app, [cfg](const QString &, bool ok) {
        if (cfg.sound)
            Sound::play(ok ? Sound::LoopOk : Sound::LoopFailed);
    });
    QObject::connect(&runner, &LoopRunner::personNeeded, &app, [cfg] {
        if (cfg.sound)
            Sound::play(Sound::PersonNeeded);
    });
    QObject::connect(&scheduler, &Scheduler::notStarted, &app, [cfg] {
        if (cfg.sound)
            Sound::play(Sound::LoopFailed);
    });
    QObject::connect(&server, &ApiServer::requestHandled, &app,
                     [](const QString &c, const QString &m, const QString &p, int code) {
                         out("api", QString("%1 %2 %3 %4").arg(c, m, p).arg(code));
                     });

    QString err;
    if (!server.start(cfg.host, quint16(cfg.port), cfg.apiKey, &err)) {
        out("fault", QString("Could not listen on port %1: %2").arg(cfg.port).arg(err));
        return 1;
    }
    out("ok", "Ant Manager API listening on " + server.url());
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &manager, &DeviceManager::refreshAsync);
    timer.start(cfg.pollInterval * 1000);
    manager.refreshAsync();
    scheduler.begin();
    return app.exec();
}

int main(int argc, char *argv[])
{
    qRegisterMetaType<Device>();
    qRegisterMetaType<DeviceList>();

    // Parse --headless before creating the app: headless needs no display.
    bool headless = false;
    for (int i = 1; i < argc; ++i)
        if (qstrcmp(argv[i], "--headless") == 0)
            headless = true;

    std::unique_ptr<QCoreApplication> app(headless ? new QCoreApplication(argc, argv)
                                                   : new QApplication(argc, argv));
    QCoreApplication::setApplicationName("Ant Manager");
    QCoreApplication::setApplicationVersion(APP_VERSION);

    QCommandLineParser parser;
    parser.setApplicationDescription("Toggle Android airplane mode over adb from a dashboard or HTTP API.");
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption headlessOpt("headless", "Run the API server only, without a window.");
    QCommandLineOption portOpt("port", "API port (headless mode; the dashboard uses Settings).", "port");
    QCommandLineOption hostOpt("host", "Address to listen on.", "host");
    QCommandLineOption keyOpt("api-key", "Require this API key.", "key");
    parser.addOptions({headlessOpt, portOpt, hostOpt, keyOpt});
    parser.process(*app);

    Config cfg = Config::load();
    if (parser.isSet(portOpt))
        cfg.port = parser.value(portOpt).toInt();
    if (parser.isSet(hostOpt))
        cfg.host = parser.value(hostOpt);
    if (parser.isSet(keyOpt))
        cfg.apiKey = parser.value(keyOpt);

    if (headless)
        return runHeadless(*app, cfg);

    auto *gui = static_cast<QApplication *>(app.get());
    gui->setDesktopFileName("ant-manager");
    Theme::loadFonts();
    QFont f(Theme::Sans);
    f.setPixelSize(13);
    gui->setFont(f);

    DeviceManager manager;
    PageWatcher watcher(&manager);
    LoopRunner runner(&manager);
    ApiServer server(&manager, &runner);
    Scheduler scheduler(&manager, &runner);
    Notifier notifier;
    connectNotifier(notifier, manager, runner, scheduler);
    MainWindow window(&manager, &server, &runner, &notifier);
    QObject::connect(&scheduler, &Scheduler::notStarted, &window, &MainWindow::loopNotStarted);
    window.show();
    scheduler.begin();
    return gui->exec();
}
