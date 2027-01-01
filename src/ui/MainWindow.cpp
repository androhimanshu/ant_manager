#include "MainWindow.h"

#include "../Adb.h"
#include "../ApiServer.h"
#include "../DeviceManager.h"
#include "../LoopRunner.h"
#include "../Notifier.h"
#include "../Sound.h"
#include "LoopsDialog.h"
#include "IpHistoryDialog.h"
#include "NetworkView.h"
#include "RunHistoryDialog.h"
#include "RunLoopDialog.h"
#include "ScheduleDialog.h"
#include "ScreensDialog.h"
#include "SettingsDialog.h"
#include "Theme.h"
#include "Toast.h"
#include "TouchDialog.h"
#include "Widgets.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QMenu>
#include <QPushButton>
#include <QSplitter>
#include <QTextBrowser>
#include <QThreadPool>
#include <QTimer>
#include <QVBoxLayout>

using namespace Theme;

static QIcon appIcon()
{
    QPixmap pm(128, 128);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(Bezel));
    p.drawRoundedRect(4, 4, 120, 120, 14, 14);
    p.setBrush(QColor(Face));
    p.drawRoundedRect(14, 14, 100, 100, 8, 8);
    p.setPen(QColor(Amber));
    p.setFont(legendFont(40, true, 2));
    p.drawText(QRect(14, 40, 100, 60), Qt::AlignCenter, "ON");
    return QIcon(pm);
}


MainWindow::MainWindow(DeviceManager *manager, ApiServer *server, LoopRunner *runner, Notifier *notifier, QWidget *parent)
    : QMainWindow(parent), m_cfg(Config::load()), m_manager(manager), m_server(server), m_runner(runner), m_notifier(notifier)
{
    m_notifier->configure(m_cfg.notify);
    Sound::configure(m_cfg.sounds, m_cfg.soundVolume);
    setWindowTitle("Ant Manager");
    setWindowIcon(appIcon());
    resize(1320, 840);
    setStyleSheet(Theme::styleSheet());
    build();

    m_manager->setCycleDelay(m_cfg.cycleDelay);
    m_runner->setFailurePictures(m_cfg.failurePictures);
    m_renderTimer = new QTimer(this);
    m_renderTimer->setSingleShot(true);
    m_renderTimer->setInterval(40);
    connect(m_renderTimer, &QTimer::timeout, this, [this] {
        render(m_latest);
        m_scanned = true;
    });
    connect(m_manager, &DeviceManager::devicesChanged, this, [this](const DeviceList &devices) {
        m_latest = devices;
        if (!m_renderTimer->isActive())
            m_renderTimer->start();
    });
    connect(m_manager, &DeviceManager::logMessage, this, &MainWindow::log);
    connect(m_manager, &DeviceManager::actionFinished, this, &MainWindow::onAction);
    connect(m_manager, &DeviceManager::ipHistoryChanged, this, [this] {
        if (m_ipHistory)
            m_ipHistory->reload();
    });
    connect(m_runner, &LoopRunner::historyChanged, this, [this] {
        if (m_runHistory)
            m_runHistory->reload();
    });
    connect(m_manager, &DeviceManager::batchFinished, this, &MainWindow::onBatch);
    connect(m_manager, &DeviceManager::touchFinished, this, &MainWindow::onTouch);
    connect(m_runner, &LoopRunner::finished, this, [this](const QString &, bool ok) { beep(ok ? Sound::LoopOk : Sound::LoopFailed); });
    connect(m_runner, &LoopRunner::personNeeded, this, [this] { beep(Sound::PersonNeeded); });
    connect(m_server, &ApiServer::requestHandled, this,
            [this](const QString &client, const QString &method, const QString &path, int code) {
                ++m_requests;
                m_requestLine->setText(QString("%1 request%2 since launch").arg(m_requests).arg(m_requests == 1 ? "" : "s"));
                log("api", QString("%1 %2 %3 %4").arg(client, method, path).arg(code));
            });

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, m_manager, &DeviceManager::refreshAsync);
    m_timer->start(m_cfg.pollInterval * 1000);
    m_manager->refreshAsync();
    if (m_cfg.autostartServer)
        startServer();
    log("info", QString("Ant Manager %1 started.").arg(APP_VERSION));
}

// ------------------------------------------------------------------ layout
void MainWindow::build()
{
    auto *root = new QWidget;
    root->setObjectName("root");
    setCentralWidget(root);
    auto *outer = new QVBoxLayout(root);
    outer->setContentsMargins(24, 20, 24, 20);
    outer->setSpacing(16);

    // header: name + plain-language summary | server
    auto *hdr = new QHBoxLayout;
    hdr->setSpacing(10);
    auto *names = new QVBoxLayout;
    names->setSpacing(2);
    auto *title = new QLabel("Ant Manager");
    title->setFont(legendFont(22, true, 0.5));
    m_summary = new QLabel;
    m_summary->setStyleSheet("color: " + LegendDim + ";");
    names->addWidget(title);
    names->addWidget(m_summary);
    hdr->addLayout(names);
    hdr->addStretch();
    auto *srv = new QVBoxLayout;
    srv->setSpacing(2);
    m_serverLine = new QLabel;
    m_serverLine->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_serverLine->setAlignment(Qt::AlignRight);
    m_requestLine = new QLabel("No requests yet");
    m_requestLine->setStyleSheet("color: " + LegendDim + "; font-size: 11px;");
    m_requestLine->setAlignment(Qt::AlignRight);
    srv->addWidget(m_serverLine);
    srv->addWidget(m_requestLine);
    hdr->addLayout(srv);

    m_copy = new QPushButton("COPY URL");
    connect(m_copy, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(m_server->url());
        log("info", "Server URL copied.");
    });
    m_serverBtn = new QPushButton;
    connect(m_serverBtn, &QPushButton::clicked, this, [this] { m_server->isRunning() ? stopServer() : startServer(); });
    auto *api = new QPushButton("API HELP");
    connect(api, &QPushButton::clicked, this, &MainWindow::showApiHelp);
    auto *settings = new QPushButton("SETTINGS");
    connect(settings, &QPushButton::clicked, this, &MainWindow::openSettings);
    auto *ips = new QPushButton("IP HISTORY");
    ips->setToolTip("The public addresses that loops stored");
    connect(ips, &QPushButton::clicked, this, [this] {
        if (!m_ipHistory) {
            m_ipHistory = new IpHistoryDialog(this);
            m_ipHistory->setAttribute(Qt::WA_DeleteOnClose);
        }
        m_ipHistory->show();
        m_ipHistory->raise();
        m_ipHistory->activateWindow();
    });
    auto *runs = new QPushButton("RUN HISTORY");
    runs->setToolTip("How the loops went, with a picture of the screen for those that failed");
    connect(runs, &QPushButton::clicked, this, [this] {
        if (!m_runHistory) {
            m_runHistory = new RunHistoryDialog(this);
            m_runHistory->setAttribute(Qt::WA_DeleteOnClose);
        }
        m_runHistory->show();
        m_runHistory->raise();
        m_runHistory->activateWindow();
    });
    auto *schedule = new QPushButton("SCHEDULE");
    schedule->setToolTip("Start loops by themselves at set times");
    connect(schedule, &QPushButton::clicked, this, [this] {
        if (!m_schedule) {
            m_schedule = new ScheduleDialog(m_manager, this);
            m_schedule->setAttribute(Qt::WA_DeleteOnClose);
        }
        m_schedule->show();
        m_schedule->raise();
        m_schedule->activateWindow();
    });
    auto *loops = new QPushButton("LOOPS");
    loops->setToolTip("Lists of steps that run on a phone again and again");
    connect(loops, &QPushButton::clicked, this, [this] { openLoops({}); });
    for (QPushButton *b : {m_copy, m_serverBtn, api, ips, runs, schedule, loops, settings}) {
        b->setObjectName("quiet");
        b->setCursor(Qt::PointingHandCursor);
        hdr->addWidget(b);
    }
    outer->addLayout(hdr);

    // master strip: actions for every phone + adding Wi-Fi phones
    auto *master = new PanelModule;
    auto *ml = new QHBoxLayout(master);
    ml->setContentsMargins(16, 12, 16, 12);
    ml->setSpacing(8);
    ml->addWidget(makeLegend("All phones", 11));
    ml->addSpacing(10);
    const struct { const char *text, *action, *tip; } all[] = {
        {"ON", "enable", "Turn airplane mode on for every online phone"},
        {"OFF", "disable", "Turn airplane mode off for every online phone"},
        {"TOGGLE", "toggle", "Flip airplane mode on every online phone"},
        {"CYCLE", "cycle", "On, wait, off for every online phone (new public IPs)"},
    };
    for (const auto &a : all) {
        auto *b = new QPushButton(a.text);
        b->setToolTip(a.tip);
        b->setMinimumWidth(78);
        b->setCursor(Qt::PointingHandCursor);
        const QString action = a.action;
        connect(b, &QPushButton::clicked, this, [this, action] { m_manager->performManyAsync(action); });
        ml->addWidget(b);
    }
    ml->addSpacing(8);
    auto *run = new QPushButton("RUN LOOP");
    run->setToolTip("Choose a loop and the phones to run it on");
    connect(run, &QPushButton::clicked, this, &MainWindow::runLoopOnPhones);
    m_stopLoops = new QPushButton("STOP LOOPS");
    m_stopLoops->setToolTip("Stop every running loop after its current step");
    m_stopLoops->setEnabled(false);
    connect(m_stopLoops, &QPushButton::clicked, this, [this] {
        for (const Device &d : m_manager->snapshot())
            m_runner->stop(d.serial);
    });
    auto *screens = new QPushButton("SCREENS");
    screens->setToolTip("Show the live screens of several phones next to each other");
    connect(screens, &QPushButton::clicked, this, &MainWindow::openScreens);
    for (QPushButton *b : {run, m_stopLoops, screens}) {
        b->setCursor(Qt::PointingHandCursor);
        ml->addWidget(b);
    }
    ml->addStretch();
    m_addr = new QLineEdit;
    m_addr->setPlaceholderText("Wi-Fi phone, e.g. 192.168.1.50:5555");
    m_addr->setFixedWidth(260);
    connect(m_addr, &QLineEdit::returnPressed, this, &MainWindow::connectWifi);
    ml->addWidget(m_addr);
    auto *add = new QPushButton("ADD");
    connect(add, &QPushButton::clicked, this, &MainWindow::connectWifi);
    ml->addWidget(add);
    ml->addSpacing(8);
    auto *rescan = new QPushButton("RESCAN");
    rescan->setToolTip("Look for phones again now");
    connect(rescan, &QPushButton::clicked, m_manager, &DeviceManager::refreshAsync);
    ml->addWidget(rescan);
    ml->addSpacing(8);
    m_soundBox = new QCheckBox("Beep");
    m_soundBox->setChecked(m_cfg.sound);
    connect(m_soundBox, &QCheckBox::toggled, this, [this](bool on) {
        m_cfg.sound = on;
        m_cfg.save();
        if (on)
            Sound::play(Sound::ActionOk);
    });
    ml->addWidget(m_soundBox);
    outer->addWidget(master);

    // network map | log display
    auto *split = new QSplitter(Qt::Horizontal);
    split->setHandleWidth(16);
    auto *map = new QWidget;
    auto *wl = new QVBoxLayout(map);
    wl->setContentsMargins(0, 0, 0, 0);
    m_network = new NetworkView;
    connect(m_network, &NetworkView::actionRequested, m_manager, &DeviceManager::performAsync);
    connect(m_network, &NetworkView::ipCheckRequested, this, [this](const QString &s) { m_manager->checkPublicIpAsync(s, 0); });
    connect(m_network, &NetworkView::loopRequested, this, &MainWindow::showLoopMenu);
    connect(m_network, &NetworkView::loopStopRequested, m_runner, &LoopRunner::stop);
    connect(m_network, &NetworkView::personDone, m_runner, &LoopRunner::personIsDone);
    connect(m_network, &NetworkView::touchRequested, this, &MainWindow::openTouch);
    wl->addWidget(m_network, 1);
    m_empty = new QLabel("<b>No phones found.</b><br><br>"
                         "Plug a phone in over USB with USB debugging turned on, "
                         "or add a Wi-Fi phone by its IP address above.");
    m_empty->setWordWrap(true);
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setStyleSheet("color: " + LegendDim + "; font-size: 13px; padding: 24px; "
                           "border: 2px dashed " + PanelLo + "; border-radius: 8px; "
                           "background: rgba(0,0,0,40);");
    wl->addWidget(m_empty);
    split->addWidget(map);

    auto *logw = new QWidget;
    auto *ll = new QVBoxLayout(logw);
    ll->setContentsMargins(0, 0, 0, 0);
    ll->setSpacing(6);
    auto *lh = new QHBoxLayout;
    lh->addWidget(makeLegend("Log", 10, LegendDim));
    lh->addStretch();
    auto *clear = new QPushButton("CLEAR");
    clear->setObjectName("quiet");
    lh->addWidget(clear);
    ll->addLayout(lh);
    m_display = new QTextBrowser;
    m_display->setObjectName("display");
    m_display->document()->setMaximumBlockCount(5000);  // loops can run for days
    connect(clear, &QPushButton::clicked, m_display, &QTextBrowser::clear);
    ll->addWidget(m_display);
    split->addWidget(logw);
    split->setSizes({960, 296});
    split->setStretchFactor(0, 1);
    outer->addWidget(split, 1);

    updateServerUi();
    render({});
    root->setFocusPolicy(Qt::ClickFocus);  // no focus ring until the user tabs
    QTimer::singleShot(0, root, [root] { root->setFocus(); });
}

// ------------------------------------------------------------------ events
void MainWindow::render(const DeviceList &devices)
{
    m_network->setDevices(devices);
    if (m_loops)
        m_loops->setDevices(devices);
    m_empty->setVisible(devices.isEmpty());

    int online = 0, air = 0, loops = 0;
    for (const Device &d : devices) {
        online += d.online();
        air += d.online() && d.airplane == 1;
        loops += d.loop.running;
    }
    m_stopLoops->setEnabled(loops > 0);
    QSet<QString> now;
    for (const Device &d : devices)
        if (d.online())
            now.insert(d.serial);
    // The phones found when the app starts make no sound.
    if (m_scanned && !(now - m_online).isEmpty())
        beep(Sound::PhoneFound);
    if (m_scanned && !(m_online - now).isEmpty())
        beep(Sound::PhoneLost);
    m_online = now;
    if (devices.isEmpty())
        m_summary->setText("Waiting for phones.");
    else
        m_summary->setText(QString("%1 of %2 phone%3 online, %4 in airplane mode%5.")
                               .arg(online).arg(devices.size()).arg(devices.size() == 1 ? "" : "s").arg(air)
                               .arg(loops ? QString(", %1 running a loop").arg(loops) : QString()));
}

void MainWindow::log(const QString &level, const QString &message)
{
    const QString color = level == "ok" ? Green
                          : level == "fault" ? Amber
                          : level == "api" ? Legend
                          : level == "info" ? Cyan : LegendDim;
    m_display->append(QString("<span style='color:#5F6B74'>%1</span>&nbsp;&nbsp;<span style='color:%2'>%3</span>")
                          .arg(QDateTime::currentDateTime().toString("HH:mm:ss"), color, message.toHtmlEscaped()));
}

void MainWindow::onAction(const QJsonObject &r)
{
    const QString name = r.value("device").toString(r.value("serial").toString());
    const bool ok = r.value("ok").toBool();
    if (ok) {
        const QString state = r.value("airplane").toBool() ? "on" : "off";
        const QString what = r.value("action").toString() == "cycle" ? "cycled, airplane mode now" : "airplane mode";
        log("ok", QString("%1: %2 %3 (%4 ms)").arg(name, what, state).arg(r.value("duration_ms").toInt()));
    } else {
        log("fault", QString("%1: %2 failed. %3").arg(name, r.value("action").toString(), r.value("error").toString()));
    }
    if (r.value("beep").toBool())
        beep(ok ? Sound::ActionOk : Sound::ActionFailed);
}

void MainWindow::onBatch(const QJsonObject &r)
{
    const QString action = r.value("action").toString();
    if (r.value("total").toInt() > 0)
        log(r.value("ok").toBool() ? "ok" : "fault",
            QString("All phones, %1: %2 of %3 succeeded").arg(action).arg(r.value("succeeded").toInt()).arg(r.value("total").toInt()));
    else
        log("fault", QString("All phones, %1: no phones are online").arg(action));
    beep(r.value("ok").toBool() ? Sound::ActionOk : Sound::ActionFailed);
}

void MainWindow::onTouch(const QJsonObject &r)
{
    const bool ok = r.value("ok").toBool();
    log(ok ? "ok" : "fault", QString("%1: %2").arg(r.value("device").toString(),
        ok ? r.value("reply").toString()
           : r.value("command").toString() + " failed. " + r.value("error").toString()));
}

void MainWindow::showLoopMenu(const QString &serial, const QPoint &position)
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    const QStringList names = LoopStore::names();
    for (const QString &name : names)
        menu->addAction(QString(name).replace('&', "&&"), this, [this, name, serial] { startLoop(name, {serial}); });
    if (names.isEmpty())
        menu->addAction("No loops yet")->setEnabled(false);
    menu->addSeparator();
    menu->addAction("Make or change loops…", this, [this, serial] { openLoops(serial); });
    menu->popup(position);
}

void MainWindow::runLoopOnPhones()
{
    if (LoopStore::names().isEmpty())
        return openLoops({});  // to make one first
    RunLoopDialog dlg(m_manager->snapshot(), m_lastLoop, this);
    if (dlg.exec() == QDialog::Accepted)
        startLoop(dlg.loop(), dlg.serials(), dlg.rounds());
}

bool MainWindow::startLoop(const QString &name, const QStringList &serials, int rounds)
{
    Loop loop;
    QString error;
    if (!LoopStore::load(name, &loop, &error)) {
        log("fault", "Loop not started: " + error);
        return false;
    }
    m_lastLoop = name;
    if (rounds >= 0)
        loop.rounds = rounds;
    bool ok = true;
    for (const QString &serial : serials) {
        if (m_runner->start(serial, loop, &error))
            continue;
        ok = false;
        const auto d = m_manager->get(serial);
        log("fault", QString("%1: loop \"%2\" not started: %3").arg(d ? d->title() : serial, name, error));
    }
    if (!ok)
        beep(Sound::LoopFailed);
    else
        toast(QString("Loop \"%1\" started on %2 phone%3")
                  .arg(name).arg(serials.size()).arg(serials.size() == 1 ? "" : "s"),
              2500, Theme::Green);
    return ok;
}

void MainWindow::openLoops(const QString &serial)
{
    if (!m_loops) {
        m_loops = new LoopsDialog(m_manager, m_runner, this);
        m_loops->setDragSteps(m_cfg.dragSteps);
        connect(m_loops, &LoopsDialog::dragStepsChanged, this, [this](bool on) {
            m_cfg.dragSteps = on;
            m_cfg.save();
        });
        m_loops->setAttribute(Qt::WA_DeleteOnClose);
    }
    if (!serial.isEmpty())
        m_loops->selectPhone(serial);
    m_loops->show();
    m_loops->raise();
    m_loops->activateWindow();
}

void MainWindow::openScreens()
{
    if (!m_screens) {
        m_screens = new ScreensDialog(m_manager, m_cfg.screens, this);
        m_screens->setAttribute(Qt::WA_DeleteOnClose);
        connect(m_screens, &ScreensDialog::changed, this, [this](const Config::Screens &config) {
            m_cfg.screens = config;
            m_cfg.save();
        });
        connect(m_screens, &ScreensDialog::touchRequested, this, &MainWindow::openTouch);
    }
    m_screens->show();
    m_screens->raise();
    m_screens->activateWindow();
}

void MainWindow::openTouch(const QString &serial)
{
    QPointer<TouchDialog> &dlg = m_touch[serial];
    if (!dlg) {
        const auto d = m_manager->get(serial);
        dlg = new TouchDialog(m_manager, serial, d ? d->title() : serial, this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setTouching(m_cfg.liveTouch);
        connect(dlg, &TouchDialog::touchingChanged, this, [this](bool on) {
            m_cfg.liveTouch = on;
            m_cfg.save();
        });
    }
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void MainWindow::beep(Sound::Event event)
{
    if (m_cfg.sound)
        Sound::play(event);
}

void MainWindow::toast(const QString &text, int ms, const QString &color)
{
    Toast::show(this, text, ms, color.isEmpty() ? Theme::Legend : color);
}

// ------------------------------------------------------------------ server
void MainWindow::startServer()
{
    QString err;
    if (m_server->start(m_cfg.host, quint16(m_cfg.port), m_cfg.apiKey, &err)) {
        log("ok", "API server listening on " + m_server->url());
        toast(QString("API server on %1").arg(m_server->url()), 2000, Theme::Green);
    } else {
        log("fault", QString("API server could not use port %1: %2. Pick another port in Settings.").arg(m_cfg.port).arg(err));
        toast(QString("Server failed: %1").arg(err), 3500, Theme::Amber);
    }
    updateServerUi();
}

void MainWindow::stopServer()
{
    m_server->stop();
    log("fault", "API server stopped. Requests are not being accepted.");
    toast("API server stopped", 2000, Theme::Amber);
    updateServerUi();
}

void MainWindow::updateServerUi()
{
    const bool on = m_server->isRunning();
    m_serverLine->setText(on ? "API server on " + m_server->url() : QString("API server stopped"));
    m_serverLine->setStyleSheet("color: " + (on ? Legend : Amber) + ";");
    m_serverBtn->setText(on ? "STOP SERVER" : "START SERVER");
    m_copy->setEnabled(on);
}

// ----------------------------------------------------------------- actions
void MainWindow::connectWifi()
{
    const QString addr = m_addr->text().trimmed();
    if (addr.isEmpty())
        return;
    log("info", "Adding " + addr);
    m_addr->clear();
    DeviceManager *m = m_manager;
    QThreadPool::globalInstance()->start([this, m, addr] {
        QString msg;
        const bool ok = Adb::connectDevice(addr, &msg);
        emit m->logMessage(ok ? "ok" : "fault", msg);
        m->refresh();
        if (ok)
            QMetaObject::invokeMethod(this, [this, addr] { toast(QString("Added %1").arg(addr), 2500, Theme::Green); },
                                      Qt::QueuedConnection);
        else
            QMetaObject::invokeMethod(this, [this, msg] { toast(msg.isEmpty() ? "Could not connect" : msg, 3500, Theme::Amber); },
                                      Qt::QueuedConnection);
    });
}

void MainWindow::showApiHelp()
{
    const QString base = m_server->isRunning() ? m_server->url()
                                               : QString("http://%1:%2").arg(ApiServer::lanIp()).arg(m_cfg.port);
    const QString key = m_cfg.apiKey.isEmpty() ? QString() : QString(" -H 'X-API-Key: %1'").arg(m_cfg.apiKey);
    const DeviceList devices = m_manager->snapshot();
    const QString serial = devices.isEmpty() ? QString("SERIAL") : devices.first().serial;
    const QStringList lines = {
        QString("curl%1 %2/api/devices").arg(key, base),
        QString("curl%1 -X POST %2/api/devices/%3/toggle").arg(key, base, serial),
        QString("curl%1 -X POST %2/api/devices/%3/enable").arg(key, base, serial),
        QString("curl%1 -X POST %2/api/devices/%3/disable").arg(key, base, serial),
        QString("curl%1 -X POST '%2/api/devices/%3/cycle?delay=5&ip=1'").arg(key, base, serial),
        QString("curl%1 %2/api/devices/%3/ip").arg(key, base, serial),
        QString("curl%1 %2/api/devices/%3/url").arg(key, base, serial),
        QString("curl%1 -N %2/api/urls/stream").arg(key, base),
        QString("curl%1 -X POST '%2/api/devices/%3/loop/start?name=My loop'").arg(key, base, serial).replace("My loop", "My%20loop"),
        QString("curl%1 %2/api/devices/%3/list").arg(key, base, serial),
        QString("curl%1 -X POST %2/api/devices/%3/tap -d '{\"text\": \"Sign in\"}'").arg(key, base, serial),
        QString("curl%1 -X POST %2/api/all/toggle").arg(key, base),
        QString("curl%1 -X POST '%2/api/connect?address=192.168.1.50:5555'").arg(key, base),
    };
    const QString text = lines.join('\n');
    QMessageBox box(this);
    box.setWindowTitle("API help");
    box.setText("Send these requests from any device on your network. GET works as well as POST, "
                "so a plain link can trigger an action. Add ip=1 to wait for the phone's new public IP. "
                "Reading URLs, loops, and touch commands such as list and tap, need an API key.");
    box.setInformativeText(QString("<pre style='font-family:\"%1\"'>%2</pre>").arg(Mono, text.toHtmlEscaped()));
    QPushButton *copy = box.addButton("Copy examples", QMessageBox::ActionRole);
    box.addButton(QMessageBox::Close);
    box.exec();
    if (box.clickedButton() == copy)
        QGuiApplication::clipboard()->setText(text);
}

void MainWindow::openSettings()
{
    SettingsDialog dlg(m_cfg, m_notifier, this);
    connect(&dlg, &SettingsDialog::notifyChanged, this, [this](const Config::Notify &config) {
        m_cfg.notify = config;
        m_cfg.save();
        m_notifier->configure(config);
    });
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QString oldHost = m_cfg.host, oldKey = m_cfg.apiKey;
    const int oldPort = m_cfg.port;
    dlg.apply(m_cfg);
    m_cfg.save();
    Sound::configure(m_cfg.sounds, m_cfg.soundVolume);
    m_notifier->configure(m_cfg.notify);
    m_manager->setCycleDelay(m_cfg.cycleDelay);
    m_runner->setFailurePictures(m_cfg.failurePictures);
    m_timer->setInterval(m_cfg.pollInterval * 1000);
    m_soundBox->setChecked(m_cfg.sound);
    if (m_server->isRunning() && (oldHost != m_cfg.host || oldPort != m_cfg.port || oldKey != m_cfg.apiKey)) {
        m_server->stop();
        startServer();
    }
    log("info", "Settings saved.");
    toast("Settings saved.", 2000, Theme::Green);
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (m_loops && !m_loops->close()) {  // it has unsaved changes
        e->ignore();
        return;
    }
    m_timer->stop();
    m_server->stop();
    QMainWindow::closeEvent(e);
}
