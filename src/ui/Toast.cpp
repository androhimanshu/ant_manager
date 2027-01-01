#include "Toast.h"
#include "Theme.h"

#include <QGraphicsOpacityEffect>
#include <QParallelAnimationGroup>
#include <QPropertyAnimation>
#include <QTimer>

using namespace Theme;

Toast::Toast(QWidget *parent) : QLabel(parent)
{
    setWindowFlags(Qt::SubWindow | Qt::FramelessWindowHint | Qt::Tool);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAlignment(Qt::AlignCenter);
    setWordWrap(true);
    setFont(legendFont(12, true, 0.3));
    setStyleSheet(QString(
                      "QLabel { background: rgba(14, 18, 21, 230); color: %1; "
                      "border: 1px solid rgba(72, 210, 242, 140); border-radius: 8px; "
                      "padding: 10px 16px; }")
                      .arg(Legend));
    auto *effect = new QGraphicsOpacityEffect(this);
    setGraphicsEffect(effect);
    m_hide.setSingleShot(true);
    connect(&m_hide, &QTimer::timeout, this, &Toast::fadeOut);
}

void Toast::show(QWidget *parent, const QString &text, int ms, const QString &color)
{
    if (!parent)
        return;
    auto *t = new Toast(parent);
    t->setText(text);
    if (!color.isEmpty())
        t->setStyleSheet(QString(
                             "QLabel { background: rgba(14, 18, 21, 230); color: %1; "
                             "border: 1px solid rgba(72, 210, 242, 140); border-radius: 8px; "
                             "padding: 10px 16px; }")
                             .arg(color));

    // Anchor near the top center of the parent.
    QPoint center = parent->rect().center();
    center.setY(40);
    QPoint global = parent->mapToGlobal(center);
    t->adjustSize();
    global.setX(global.x() - t->width() / 2);
    QPoint startPos = global;
    startPos.setY(global.y() - 20);  // start slightly higher for slide-up
    t->move(startPos);

    auto *effect = qobject_cast<QGraphicsOpacityEffect *>(t->graphicsEffect());
    if (effect)
        effect->setOpacity(0.0);
    t->QWidget::show();

    // Fade in + slide down slightly into place.
    auto *fadeIn = new QPropertyAnimation(effect, "opacity", t);
    fadeIn->setDuration(200);
    fadeIn->setStartValue(0.0);
    fadeIn->setEndValue(1.0);

    auto *slide = new QPropertyAnimation(t, "pos", t);
    slide->setDuration(200);
    slide->setStartValue(startPos);
    slide->setEndValue(global);
    slide->setEasingCurve(QEasingCurve::OutCubic);

    QParallelAnimationGroup *group = new QParallelAnimationGroup(t);
    group->addAnimation(fadeIn);
    group->addAnimation(slide);
    group->start(QAbstractAnimation::DeleteWhenStopped);

    QObject::connect(group, &QParallelAnimationGroup::finished, [t, ms] {
        t->m_hide.start(ms);
    });
}

void Toast::fadeOut()
{
    auto *effect = qobject_cast<QGraphicsOpacityEffect *>(graphicsEffect());
    if (!effect)
        return;
    auto *out = new QPropertyAnimation(effect, "opacity", this);
    out->setDuration(260);
    out->setStartValue(effect->opacity());
    out->setEndValue(0.0);
    connect(out, &QPropertyAnimation::finished, this, [this] {
        hide();
        deleteLater();
    });
    out->start(QPropertyAnimation::DeleteWhenStopped);
}
