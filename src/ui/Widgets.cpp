#include "Widgets.h"

#include "Theme.h"

#include <QGraphicsDropShadowEffect>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QVariantAnimation>

using namespace Theme;

QLabel *makeLegend(const QString &text, int px, const QString &color)
{
    auto *l = new QLabel(text.toUpper());
    l->setFont(legendFont(px));
    l->setStyleSheet("color: " + (color.isEmpty() ? Legend : color) + ";");
    return l;
}

// Crossfades the phone icon's screen color between states so a state change
// is easy to spot even without reading the symbol.
void PhoneButton::setAnimColor(const QColor &c)
{
    m_animColor = c;
    update();
}

// ----------------------------------------------------------- PanelModule
void PanelModule::paintEvent(QPaintEvent *e)
{
    QPainter p(this);
    const QRect r = rect();
    p.fillRect(r, QColor(Theme::Panel));  // qualified: QFrame::Panel would shadow it
    p.setPen(QColor(PanelHi));
    p.drawLine(r.topLeft(), r.topRight());
    p.setPen(QColor(PanelLo));
    p.drawLine(r.bottomLeft(), r.bottomRight());
    p.end();
    QFrame::paintEvent(e);
}

// ----------------------------------------------------------- PhoneButton
PhoneButton::PhoneButton(QWidget *parent) : QAbstractButton(parent)
{
    setFixedSize(66, 124);
    setAttribute(Qt::WA_Hover);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);

    m_colorAnim = new QVariantAnimation(this);
    m_colorAnim->setDuration(300);
    connect(m_colorAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        setAnimColor(v.value<QColor>());
    });
    m_animColor = QColor(Face);
    m_color = QColor(Face);
}

void PhoneButton::setState(const QString &color, bool airplane, int battery, bool charging)
{
    m_airplane = airplane;
    m_battery = battery;
    m_charging = charging;
    const QColor target = color.isEmpty() ? QColor(Face) : QColor(color);
    if (m_colorAnim->state() == QAbstractAnimation::Running)
        m_colorAnim->stop();
    m_colorAnim->setStartValue(m_animColor);
    m_colorAnim->setEndValue(target);
    m_colorAnim->start();
    m_color = target;
    update();
}

void PhoneButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF body = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
    const bool hot = isEnabled() && underMouse();
    p.setPen(QPen(QColor(hasFocus() ? Cyan : hot ? Legend : PanelLo), hasFocus() ? 2.5 : 1.5));
    p.setBrush(QColor(Bezel));
    p.drawRoundedRect(body, 10, 10);

    const QRectF screen = body.adjusted(5, 10, -5, -10);
    const bool known = m_animColor.isValid() && m_animColor != QColor(Face);
    p.setPen(Qt::NoPen);
    p.setBrush(known ? (isDown() ? m_animColor.darker(120) : m_animColor) : QColor(Face));
    p.drawRoundedRect(screen, 3, 3);
    p.setBrush(QColor(PanelLo));
    p.drawRoundedRect(QRectF(body.center().x() - 8, body.top() + 4, 16, 2.5), 1, 1);

    const QColor ink(known ? Bezel : LegendDim);
    const QPointF c(screen.center().x(), screen.top() + 34);
    p.setBrush(ink);
    if (known && m_airplane) {
        // airplane seen from above, nose up
        QPainterPath a;
        a.moveTo(0, -20);
        a.cubicTo(3, -17, 3, -12, 3, -7);
        for (auto [x, y] : {std::pair{19, 5}, {19, 9}, {3, 4}, {2.5, 13}, {8, 17}, {8, 20}, {0, 18},
                            {-8, 20}, {-8, 17}, {-2.5, 13}, {-3, 4}, {-19, 9}, {-19, 5}, {-3, -7}})
            a.lineTo(x, y);
        a.cubicTo(-3, -12, -3, -17, 0, -20);
        p.drawPath(a.translated(c));
    } else if (known) {
        for (int i = 0; i < 4; ++i) {  // signal bars
            const qreal h = 8 + 7 * i;
            p.drawRect(QRectF(c.x() - 17 + 9 * i, c.y() + 15 - h, 7, h));
        }
    } else {
        p.setPen(ink);
        p.setFont(legendFont(26, true, 0));
        p.drawText(QRectF(screen.left(), c.y() - 20, screen.width(), 40), Qt::AlignCenter, "?");
    }

    p.setPen(ink);
    if (known) {
        p.setFont(legendFont(14, true, 0.5));
        p.drawText(QRectF(screen.left(), screen.top() + 57, screen.width(), 18), Qt::AlignCenter, m_airplane ? "ON" : "OFF");
    }
    if (m_battery >= 0) {
        p.setFont(legendFont(11, false, 0));
        p.drawText(QRectF(screen.left(), screen.bottom() - 21, screen.width(), 16), Qt::AlignCenter,
                   QString("%1%%2").arg(m_battery).arg(m_charging ? "+" : ""));
    }
}

// ---------------------------------------------------------------- Readout
Readout::Readout(QWidget *parent) : QAbstractButton(parent)
{
    setFixedHeight(36);
    setAttribute(Qt::WA_Hover);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    m_color = Unlit;
}

void Readout::setValue(const QString &text, const QString &color)
{
    setText(text);
    m_color = color;
    update();
}

void Readout::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(QColor(hasFocus() ? Cyan : underMouse() ? LegendDim : Bezel), hasFocus() ? 2 : 3));
    p.setBrush(QColor(Display));
    p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 3, 3);
    p.setFont(legendFont(15, false, 0.5));
    p.setPen(QColor(m_color));
    p.drawText(r, Qt::AlignCenter, text());
}

// ------------------------------------------------------------ GlowButton
GlowButton::GlowButton(const QString &text, QWidget *parent)
    : QPushButton(text, parent), m_glow(new QGraphicsDropShadowEffect(this)), m_pulse(new QVariantAnimation(this))
{
    setProperty("glow", true);  // for the style sheet
    setAutoDefault(false);  // or Enter in a field of the dialog could press it
    setCursor(Qt::PointingHandCursor);
    m_glow->setOffset(0, 0);
    m_glow->setColor(QColor(Amber));
    m_glow->setBlurRadius(6);
    setGraphicsEffect(m_glow);
    m_pulse->setDuration(1400);
    m_pulse->setStartValue(6.0);
    m_pulse->setKeyValueAt(0.5, 26.0);
    m_pulse->setEndValue(6.0);
    m_pulse->setEasingCurve(QEasingCurve::InOutSine);
    m_pulse->setLoopCount(-1);
    connect(m_pulse, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { m_glow->setBlurRadius(v.toReal()); });
}

void GlowButton::showEvent(QShowEvent *e)
{
    QPushButton::showEvent(e);
    m_pulse->start();
}

void GlowButton::hideEvent(QHideEvent *e)
{
    m_pulse->stop();
    QPushButton::hideEvent(e);
}
