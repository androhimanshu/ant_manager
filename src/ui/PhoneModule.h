#pragma once

#include "../Device.h"
#include "Widgets.h"

class QLabel;
class QPushButton;
class QTimer;

// One phone on the network map: a phone icon that shows and toggles airplane
// mode (red = on, green = off), its public IP, and the last result.
class PhoneModule : public PanelModule
{
    Q_OBJECT
public:
    static constexpr int Width = 312, Height = 260;

    explicit PhoneModule(const QString &serial, QWidget *parent = nullptr);
    void updateFrom(const Device &d);

    QString linkColor() const { return m_color; }
    bool isLinked() const { return m_linked; }
    // true while a command runs, and for at least a second so quick ones are seen
    bool showsActivity() const;
    // true while a loop is waiting (between steps or during a wait step)
    bool isWaiting() const;

    // Wire animation state for smooth crossfading between busy/waiting/idle.
    enum WireState { WireIdle, WireWaiting, WireBusy };
    WireState wireState() const;
    WireState wireTarget() const;  // target state during crossfade
    qreal wireTransition() const;  // 0-1: blend from current state to target state
    bool isWireTransitioning() const { return m_wireTransition > 0.0; }

signals:
    void actionRequested(const QString &serial, const QString &action);
    void ipCheckRequested(const QString &serial);
    void touchRequested(const QString &serial);
    void loopRequested(const QString &serial, const QPoint &menuPosition);
    void loopStopRequested(const QString &serial);
    void personDone(const QString &serial);  // with the CAPTCHA that the loop waits for

private:
    QString m_serial, m_color, m_lastIp;
    bool m_linked = false, m_busy = false, m_looping = false, m_waiting = false;
    qint64 m_activeUntil = 0, m_lastTime = 0;
    QLabel *m_name, *m_page, *m_meta, *m_note, *m_rounds;
    Readout *m_ip;
    PhoneButton *m_phone;
    QPushButton *m_toggle, *m_cycle, *m_touch, *m_loop, *m_continue;
    QTimer *m_ipFlash = nullptr;

    WireState m_wireState = WireIdle;   // fully established state
    WireState m_wireTarget = WireIdle;  // state we're transitioning toward
    qreal m_wireTransition = 0.0;       // 0-1 interpolation progress
    QTimer *m_wireTransitionTimer = nullptr;

    void advanceWireTransition();
};
