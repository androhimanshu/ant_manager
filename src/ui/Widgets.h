#pragma once

#include <QAbstractButton>
#include <QFrame>

class QLabel;

QLabel *makeLegend(const QString &text, int px = 11, const QString &color = {});

// Flat overhead-panel module with a subtle bevel.
class PanelModule : public QFrame
{
public:
    using QFrame::QFrame;

protected:
    void paintEvent(QPaintEvent *e) override;
};

// Phone-shaped button: the screen is red while airplane mode is on and green
// while it is off, with a matching symbol so colour is not the only cue.
class PhoneButton : public QAbstractButton
{
    Q_OBJECT
public:
    explicit PhoneButton(QWidget *parent = nullptr);
    void setState(const QString &color, bool airplane, int battery, bool charging);  // empty = unknown

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString m_color;
    bool m_airplane = false, m_charging = false;
    int m_battery = -1;
};

// Small black display window (like a cockpit readout); clickable.
class Readout : public QAbstractButton
{
    Q_OBJECT
public:
    explicit Readout(QWidget *parent = nullptr);
    void setValue(const QString &text, const QString &color);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString m_color;
};
