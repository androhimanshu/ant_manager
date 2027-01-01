#include "PhoneModule.h"

#include "Theme.h"

#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

using namespace Theme;

PhoneModule::PhoneModule(const QString &serial, QWidget *parent) : PanelModule(parent), m_serial(serial)
{
    setFixedSize(Width, Height);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(12, 10, 12, 10);
    lay->setSpacing(8);

    m_name = new QLabel;
    m_name->setFont(legendFont(15, true, 0.6));
    lay->addWidget(m_name);
    m_page = new QLabel;  // what Chromium shows
    m_page->setTextFormat(Qt::PlainText);
    m_page->setFixedHeight(22);
    m_page->setStyleSheet("color: " + LegendDim + "; font-size: 11px;");
    lay->addWidget(m_page);
    m_rounds = new QLabel;  // round counter while a loop runs
    m_rounds->setTextFormat(Qt::PlainText);
    m_rounds->setFixedHeight(28);
    m_rounds->setAlignment(Qt::AlignCenter);
    m_rounds->setVisible(false);
    m_rounds->setStyleSheet("color: " + Cyan + "; font-size: 15px; font-weight: bold; "
                            "background: rgba(72, 210, 242, 20); border-radius: 4px; "
                            "border: 1px solid " + Cyan + ";");
    lay->addWidget(m_rounds);

    auto *body = new QHBoxLayout;
    body->setSpacing(10);
    m_phone = new PhoneButton;
    connect(m_phone, &PhoneButton::clicked, this, [this] { emit actionRequested(m_serial, "toggle"); });
    body->addWidget(m_phone, 0, Qt::AlignTop);

    auto *col = new QVBoxLayout;
    col->setSpacing(5);
    m_meta = new QLabel;
    m_meta->setStyleSheet("color: " + LegendDim + "; font-size: 12px;");
    m_meta->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_meta->setWordWrap(true);
    col->addWidget(m_meta);
    m_ip = new Readout;
    m_ip->setFixedHeight(36);
    connect(m_ip, &Readout::clicked, this, [this] { emit ipCheckRequested(m_serial); });
    col->addWidget(m_ip);

    m_ipFlash = new QTimer(this);
    m_ipFlash->setSingleShot(true);
    connect(m_ipFlash, &QTimer::timeout, this, [this] {
        m_ip->setStyleSheet(QString());
    });

    m_wireTransitionTimer = new QTimer(this);
    m_wireTransitionTimer->setInterval(30);  // smooth 30 ms steps
    connect(m_wireTransitionTimer, &QTimer::timeout, this, &PhoneModule::advanceWireTransition);
    m_note = new QLabel;
    m_note->setTextFormat(Qt::PlainText);
    m_note->setWordWrap(true);
    m_note->setFixedHeight(50);
    m_note->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    col->addWidget(m_note);
    col->addStretch();

    auto *row = new QHBoxLayout;
    row->setSpacing(8);
    m_toggle = new QPushButton("TOGGLE");
    m_toggle->setToolTip("Flip airplane mode");
    connect(m_toggle, &QPushButton::clicked, this, [this] { emit actionRequested(m_serial, "toggle"); });
    m_cycle = new QPushButton("CYCLE");
    m_cycle->setToolTip("Turn airplane mode on, wait, then turn it off (gets a new public IP)");
    connect(m_cycle, &QPushButton::clicked, this, [this] { emit actionRequested(m_serial, "cycle"); });
    m_touch = new QPushButton("TOUCH");
    m_touch->setToolTip("See the phone's screen live, and tap, swipe and type there");
    connect(m_touch, &QPushButton::clicked, this, [this] { emit touchRequested(m_serial); });
    m_loop = new QPushButton("LOOP");
    connect(m_loop, &QPushButton::clicked, this, [this] {
        m_looping ? emit loopStopRequested(m_serial) : emit loopRequested(m_serial, m_loop->mapToGlobal(QPoint(0, m_loop->height())));
    });
    m_continue = new GlowButton("CONTINUE");
    m_continue->setToolTip("You have completed the CAPTCHA on the phone. The loop usually notices by itself.");
    m_continue->setVisible(false);
    connect(m_continue, &QPushButton::clicked, this, [this] { emit personDone(m_serial); });
    for (QPushButton *b : {m_continue, m_toggle, m_cycle, m_touch, m_loop}) {
        b->setObjectName("small");
        b->setCursor(Qt::PointingHandCursor);
        row->addWidget(b, 1);
    }
    col->addLayout(row);
    body->addLayout(col, 1);
    lay->addLayout(body, 1);
}

bool PhoneModule::showsActivity() const
{
    return m_busy || QDateTime::currentMSecsSinceEpoch() < m_activeUntil;
}

bool PhoneModule::isWaiting() const
{
    return m_waiting;
}

PhoneModule::WireState PhoneModule::wireState() const
{
    return m_wireState;
}

PhoneModule::WireState PhoneModule::wireTarget() const
{
    return m_wireTarget;
}

qreal PhoneModule::wireTransition() const
{
    return m_wireTransition;
}

void PhoneModule::advanceWireTransition()
{
    m_wireTransition += 0.08;  // ~250 ms crossfade at 30 ms ticks
    if (m_wireTransition >= 1.0) {
        m_wireTransition = 0.0;
        m_wireState = m_wireTarget;
        m_wireTransitionTimer->stop();
    }
}

void PhoneModule::updateFrom(const Device &d)
{
    // red = airplane mode on, green = off, grey = can't be read
    m_linked = d.online() && d.airplane >= 0;
    if ((d.busy && !m_busy) || (d.lastTime != m_lastTime && !m_busy))
        m_activeUntil = QDateTime::currentMSecsSinceEpoch() + 1000;
    m_busy = d.busy;
    m_lastTime = d.lastTime;
    // Waiting: loop is running but not actively doing an action (wait step or between rounds)
    m_waiting = d.online() && d.loop.running && !d.busy;

    // Determine the wire animation target state and start crossfade if it changed.
    WireState target = WireIdle;
    if (m_busy)
        target = WireBusy;
    else if (m_waiting)
        target = WireWaiting;

    if (target != m_wireTarget) {
        bool wasTransitioning = m_wireTransition > 0.0;
        if (!wasTransitioning)
            m_wireState = m_wireTarget;  // old state becomes the "from" state
        m_wireTarget = target;           // new state is the "to" state
        m_wireTransition = 0.0;
        m_wireTransitionTimer->start();  // always run crossfade timer
    }
    m_color = !m_linked ? PanelHi : d.airplane == 1 ? Red : Green;

    m_name->setText(m_name->fontMetrics().elidedText(d.title().toUpper(), Qt::ElideRight, Width - 24));
    m_name->setToolTip(d.title());
    QString meta = d.serial + '\n' + (d.transport == "wifi" ? "Wi-Fi" : "USB");
    if (!d.android.isEmpty())
        meta += ", Android " + d.android;
    m_meta->setText(meta);

    // page open in Chromium
    QString page = "Chromium not connected", pageTip = "Open the Chromium build that reports its page.";
    if (d.page.known && d.page.url.isEmpty()) {
        page = "No page open";
        pageTip.clear();
    } else if (d.page.known) {
        page = d.page.url;
        for (const char *prefix : {"https://", "http://"})
            if (page.startsWith(prefix))
                page.remove(0, int(qstrlen(prefix)));
        pageTip = "<p>" + d.page.title.toHtmlEscaped() + "</p><p>" + d.page.url.left(500).toHtmlEscaped() + "</p>";
        if (d.page.incognito)
            pageTip += "<p>Incognito</p>";
        if (!d.page.foreground)
            pageTip += "<p>Chromium is in the background.</p>";
    }
    const QString pageStyle = "color: " + (d.page.known && d.page.foreground ? Cyan : LegendDim) + "; font-size: 11px;";
    if (m_page->styleSheet() != pageStyle)
        m_page->setStyleSheet(pageStyle);
    m_page->setText(d.online() ? m_page->fontMetrics().elidedText(page.left(300), Qt::ElideRight, Width - 24) : QString());
    m_page->setToolTip(d.online() ? pageTip : QString());

    // public IP readout
    QString ipTip = "The address websites see for this phone. Click to check again.";
    if (!d.online()) {
        m_ip->setValue("----", Unlit);
        m_lastIp.clear();
    } else if (d.ipChecking)
        m_ip->setValue(d.ipReconnecting ? "CONNECTING" : "CHECKING", Cyan);
    else if (d.airplane == 1)
        m_ip->setValue("NO SIGNAL", Unlit);
    else if (!d.publicIp.isEmpty()) {
        const bool changed = d.publicIp != m_lastIp && !m_lastIp.isEmpty();
        m_ip->setValue(d.publicIp, Green);
        if (changed) {
            m_ip->setStyleSheet("color: " + Amber + ";");
            m_ipFlash->start(600);
        }
        m_lastIp = d.publicIp;
    } else if (d.ipCheckedAt > 0) {
        m_ip->setValue(d.ipError.startsWith("no internet") ? "NO INTERNET" : "IP UNKNOWN", Amber);
        ipTip = "Last check: " + d.ipError + ". Click to check again.";
    } else
        m_ip->setValue("----", Unlit);
    m_ip->setToolTip(ipTip);
    m_ip->setEnabled(d.online() && !d.ipChecking);

    // status note
    QString note, noteColor = LegendDim, tip;
    if (!d.online()) {
        noteColor = Amber;
        if (d.state == "unauthorized")
            note = "Allow USB debugging on the phone.";
        else if (d.state == "offline")
            note = "Phone is offline. Reconnect it.";
        else if (d.state == "no permissions")
            note = "Fix adb permissions (udev rules).";
        else
            note = "Phone is " + d.state + ".";
    } else if (d.lastTime && d.lastOk == 0) {
        noteColor = Amber;
        note = d.lastAction.left(1).toUpper() + d.lastAction.mid(1) + " failed. Details are in the log.";
        tip = d.lastMessage;
    } else if (d.lastTime) {
        note = QString("%1 done at %2.")
                   .arg(d.lastAction.left(1).toUpper() + d.lastAction.mid(1),
                        QDateTime::fromMSecsSinceEpoch(d.lastTime).toString("HH:mm"));
    }

    if (d.online() && d.loop.running) {
        note = d.loop.text;
        noteColor = d.loop.failed ? Amber : Legend;
        if (d.loop.failed)  // a CAPTCHA: the time left gets the line of the step number
            note = note.section('\n', 1).replace(", ", "\n");
        // Round counter badge.
        if (d.loop.rounds > 0)
            m_rounds->setText(QString("Round %1/%2").arg(d.loop.round).arg(d.loop.rounds));
        else
            m_rounds->setText(QString("Round %1").arg(d.loop.round));
        m_rounds->setStyleSheet("color: " + Cyan + "; font-size: 10px; font-weight: bold;");
        m_rounds->setVisible(true);
    } else if (d.busy) {
        m_rounds->setVisible(false);
        note = d.busyText;
        noteColor = Legend;
    } else if (d.online() && !d.loop.text.isEmpty()) {
        m_rounds->setVisible(false);
        note = d.loop.text;
        noteColor = d.loop.failed ? Amber : LegendDim;
    } else {
        m_rounds->setVisible(false);
    }
    // The step of a loop is on a line of its own, and can be long.
    QStringList lines = note.split('\n');
    if (lines.size() > 1) {
        tip = lines[1];
        lines[1] = m_note->fontMetrics().elidedText(lines[1], Qt::ElideRight, Width - 24 - m_phone->sizeHint().width() - 16);
    }
    m_note->setText(lines.join('\n'));
    m_note->setToolTip(tip);
    const QString style = "color: " + noteColor + "; font-size: 11px;";
    if (m_note->styleSheet() != style)  // re-applying a style sheet is slow
        m_note->setStyleSheet(style);

    const bool ready = d.online() && !d.busy;
    m_phone->setState(m_linked ? m_color : QString(), d.airplane == 1, d.battery, d.charging);
    m_phone->setToolTip(!m_linked ? "Airplane mode unknown"
                        : d.airplane == 1 ? "Airplane mode is on. Click to turn it off."
                                          : "Airplane mode is off. Click to turn it on.");
    m_phone->setEnabled(ready);
    m_toggle->setEnabled(ready);
    m_cycle->setEnabled(ready);
    m_touch->setEnabled(d.online());

    // Visual feedback while an action is in progress.
    const QString busyStyle = "color: " + Amber + "; font-weight: bold;";
    if (d.busy) {
        m_toggle->setStyleSheet(busyStyle);
        m_cycle->setStyleSheet(busyStyle);
        m_touch->setStyleSheet(busyStyle);
    } else {
        m_toggle->setStyleSheet(QString());
        m_cycle->setStyleSheet(QString());
        m_touch->setStyleSheet(QString());
    }
    m_looping = d.loop.running;
    // It takes the place of the two that would get in the way then.
    const bool needsPerson = d.online() && d.loop.running && d.loop.failed;
    if (needsPerson) {
        m_toggle->hide();
        m_cycle->hide();
    }
    m_continue->setVisible(needsPerson);
    if (!needsPerson) {
        m_toggle->show();
        m_cycle->show();
    }
    m_loop->setText(m_looping ? "STOP" : "LOOP");
    m_loop->setToolTip(m_looping ? "Stop the loop after the current step" : "Choose a loop to run on this phone");
    m_loop->setEnabled(d.online() || m_looping);
}
