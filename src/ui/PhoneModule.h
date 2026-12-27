#pragma once

#include "../Device.h"
#include "Widgets.h"

class QLabel;
class QPushButton;

// One phone on the network map: a phone icon that shows and toggles airplane
// mode (red = on, green = off), its public IP, and the last result.
class PhoneModule : public PanelModule
{
    Q_OBJECT
public:
    static constexpr int Width = 312, Height = 194;

    explicit PhoneModule(const QString &serial, QWidget *parent = nullptr);
    void updateFrom(const Device &d);

    QString linkColor() const { return m_color; }
    bool isLinked() const { return m_linked; }
    // true while a command runs, and for at least a second so quick ones are seen
    bool showsActivity() const;

signals:
    void actionRequested(const QString &serial, const QString &action);
    void ipCheckRequested(const QString &serial);
    void touchRequested(const QString &serial);
    void loopRequested(const QString &serial, const QPoint &menuPosition);
    void loopStopRequested(const QString &serial);
    void personDone(const QString &serial);  // with the CAPTCHA that the loop waits for

private:
    QString m_serial, m_color;
    bool m_linked = false, m_busy = false, m_looping = false;
    qint64 m_activeUntil = 0, m_lastTime = 0;
    QLabel *m_name, *m_page, *m_meta, *m_note;
    Readout *m_ip;
    PhoneButton *m_phone;
    QPushButton *m_toggle, *m_cycle, *m_touch, *m_loop, *m_continue;
};
