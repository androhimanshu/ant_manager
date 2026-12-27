#include "PhoneModule.h"

#include "Theme.h"

#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

using namespace Theme;

PhoneModule::PhoneModule(const QString &serial, QWidget *parent) : PanelModule(parent), m_serial(serial)
{
    setFixedSize(Width, Height);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(12, 10, 12, 10);
    lay->setSpacing(6);

    m_name = new QLabel;
    m_name->setFont(legendFont(13, true, 0.6));
    lay->addWidget(m_name);
    m_page = new QLabel;  // what Chromium shows
    m_page->setTextFormat(Qt::PlainText);
    m_page->setFixedHeight(16);
    lay->addWidget(m_page);

    auto *body = new QHBoxLayout;
    body->setSpacing(12);
    m_phone = new PhoneButton;
    connect(m_phone, &PhoneButton::clicked, this, [this] { emit actionRequested(m_serial, "toggle"); });
    body->addWidget(m_phone, 0, Qt::AlignTop);

    auto *col = new QVBoxLayout;
    col->setSpacing(4);
    m_meta = new QLabel;
    m_meta->setStyleSheet("color: " + LegendDim + "; font-size: 11px;");
    m_meta->setTextInteractionFlags(Qt::TextSelectableByMouse);
    col->addWidget(m_meta);
    m_ip = new Readout;
    m_ip->setFixedHeight(30);
    connect(m_ip, &Readout::clicked, this, [this] { emit ipCheckRequested(m_serial); });
    col->addWidget(m_ip);
    m_note = new QLabel;
    m_note->setTextFormat(Qt::PlainText);
    m_note->setWordWrap(true);
    m_note->setFixedHeight(30);
    m_note->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    col->addWidget(m_note);
    col->addStretch();

    auto *row = new QHBoxLayout;
    row->setSpacing(6);
    m_toggle = new QPushButton("TOGGLE");
    m_toggle->setToolTip("Flip airplane mode");
    connect(m_toggle, &QPushButton::clicked, this, [this] { emit actionRequested(m_serial, "toggle"); });
    m_cycle = new QPushButton("CYCLE");
    m_cycle->setToolTip("Turn airplane mode on, wait, then turn it off (gets a new public IP)");
    connect(m_cycle, &QPushButton::clicked, this, [this] { emit actionRequested(m_serial, "cycle"); });
    m_touch = new QPushButton("TOUCH");
    m_touch->setToolTip("See what is on Chromium's screen, and tap, swipe and type there");
    connect(m_touch, &QPushButton::clicked, this, [this] { emit touchRequested(m_serial); });
    m_loop = new QPushButton("LOOP");
    connect(m_loop, &QPushButton::clicked, this, [this] {
        m_looping ? emit loopStopRequested(m_serial) : emit loopRequested(m_serial, m_loop->mapToGlobal(QPoint(0, m_loop->height())));
    });
    m_continue = new QPushButton("CONTINUE");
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

void PhoneModule::updateFrom(const Device &d)
{
    // red = airplane mode on, green = off, grey = can't be read
    m_linked = d.online() && d.airplane >= 0;
    if ((d.busy && !m_busy) || (d.lastTime != m_lastTime && !m_busy))
        m_activeUntil = QDateTime::currentMSecsSinceEpoch() + 1000;
    m_busy = d.busy;
    m_lastTime = d.lastTime;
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
    if (!d.online())
        m_ip->setValue("----", Unlit);
    else if (d.ipChecking)
        m_ip->setValue(d.ipReconnecting ? "CONNECTING" : "CHECKING", Cyan);
    else if (d.airplane == 1)
        m_ip->setValue("NO SIGNAL", Unlit);
    else if (!d.publicIp.isEmpty())
        m_ip->setValue(d.publicIp, Green);
    else if (d.ipCheckedAt > 0) {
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
    } else if (d.busy) {
        note = d.busyText;
        noteColor = Legend;
    } else if (d.online() && !d.loop.text.isEmpty()) {
        note = d.loop.text;
        noteColor = d.loop.failed ? Amber : LegendDim;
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
