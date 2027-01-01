#pragma once

#include <QStyledItemDelegate>

// Draws a step of a loop: its number, how it went, its text and a detail such
// as the time it has been running.
class StepDelegate : public QStyledItemDelegate
{
public:
    enum Role { StateRole = Qt::UserRole + 1, DepthRole, DetailRole, ProblemRole, BlockRole, GroupRole, FlashRole };  // FlashRole: 0-1 pulse when state just changed
    // Todo is a step of a running loop that has not been reached.
    enum State { Idle, Todo, Running, Done, Skipped, Failed, Yes, No, Stopped };

    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

    static void drawMark(QPainter *p, const QRectF &box, State state);
};
