#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QListWidget>
#include <QPair>

#include <functional>

// The steps of a loop. Rows can be dragged: they lift and follow the mouse,
// while the others slide apart to show where they would land. The list only
// reports the move, as the loop decides what it does.
class StepList : public QListWidget
{
public:
    std::function<QPair<int, int>(int row)> span;  // the rows that move with this one: first, count
    std::function<void(int row, int to)> onMove;   // to: the row it goes above, counted before the move

    explicit StepList(QWidget *parent = nullptr);
    ~StepList() override;
    bool isDragging() const { return m_dragging; }
    void setCanDrag(bool on);

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    void hideEvent(QHideEvent *e) override;
    void timerEvent(QTimerEvent *e) override;
    void paintEvent(QPaintEvent *e) override;

private:
    void startDrag();
    void endDrag(bool move);
    void reset();       // at once, without an animation
    void updateSlot();  // where the lifted rows would land
    void animate();
    double scrolled() const;
    double slotTop() const;
    bool isLifted(int row) const { return row >= m_first && row < m_first + m_count; }

    // Positions are those in the whole list, however far it is scrolled.
    QList<double> m_tops, m_heights;  // of the rows, when nothing moves
    QList<double> m_shift;            // how far each row is drawn from there; empty when nothing moves
    int m_pressed = -1;               // the row under the mouse button
    QPoint m_pressPos, m_mouse;
    bool m_canDrag = true;
    bool m_dragging = false;
    bool m_dragged = false;  // since the button was pressed, even if that has been cancelled
    int m_first = 0, m_count = 0;  // the lifted rows, also while they settle
    int m_slot = 0;                // how many of the other rows are above them
    double m_grab = 0;             // from the top of the lifted rows to the mouse
    double m_lift = 0;             // 0 to 1, for the shadow
    int m_timer = 0;
    QElapsedTimer m_clock;
};
