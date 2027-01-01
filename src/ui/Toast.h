#pragma once

#include <QLabel>
#include <QTimer>

// A small, temporary message that slides in near the top of the window,
// stays for a while, then fades out. Non-blocking and stackable.
class Toast : public QLabel
{
    Q_OBJECT
public:
    explicit Toast(QWidget *parent = nullptr);

    // Show a toast anchored to parent. color: a Theme color (default: Legend).
    static void show(QWidget *parent, const QString &text, int ms = 2500,
                     const QString &color = QStringLiteral("#F1F3EE"));

private:
    QTimer m_hide;
    qreal m_opacity = 0.0;

    void fadeIn();
    void fadeOut();
};
