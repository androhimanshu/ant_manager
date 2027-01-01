#pragma once

#include <QPushButton>
#include <QAbstractButton>
#include <QFrame>
#include <QVariantAnimation>
#include <QColor>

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
    Q_PROPERTY(QColor animColor READ animColor WRITE setAnimColor)
public:
    explicit PhoneButton(QWidget *parent = nullptr);
    void setState(const QString &color, bool airplane, int battery, bool charging);  // empty = unknown

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QColor m_color, m_animColor;
    bool m_airplane = false, m_charging = false;
    int m_battery = -1;
    QVariantAnimation *m_colorAnim = nullptr;

    QColor animColor() const { return m_animColor; }
    void setAnimColor(const QColor &c);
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

class QGraphicsDropShadowEffect;
class QVariantAnimation;

// An amber button with a glow that swells and fades, for when a person is needed.
class GlowButton : public QPushButton
{
    Q_OBJECT
public:
    explicit GlowButton(const QString &text, QWidget *parent = nullptr);

protected:
    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;

private:
    QGraphicsDropShadowEffect *m_glow;
    QVariantAnimation *m_pulse;  // runs only while the button is shown
};
