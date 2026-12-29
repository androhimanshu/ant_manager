#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QListWidget>

#include <functional>

// The steps of a loop. Several can be selected. The selected rows can be dragged: they
// lift, gather and follow the mouse, while the others slide apart to show where they would
// land. The list only reports the move, as the loop decides what it does.
class StepList : public QListWidget
{
public:
    std::function<QList<int>(const QList<int> &rows)> movedWith;  // all rows that move if these do, sorted
    // row: the one under the mouse. to: how many of the rows that stay will be above them.
    std::function<void(const QList<int> &rows, int row, int to)> onMove;

    explicit StepList(QWidget *parent = nullptr);
    ~StepList() override;
    bool isDragging() const { return m_dragging; }
    QList<int> selectedRows() const;  // sorted
    // Selects only this row. The one of QListWidget would add it to the others.
    void setCurrentRow(int row, QItemSelectionModel::SelectionFlags how = QItemSelectionModel::ClearAndSelect) { QListWidget::setCurrentRow(row, how); }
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
    double liftedHeight() const;
    double liftedTop() const;  // of the first one, where the mouse holds them
    void placeLifted();
    bool isLifted(int row) const { return m_lifted.contains(row); }

    // Positions are those in the whole list, however far it is scrolled.
    QList<double> m_tops, m_heights;  // of the rows, when nothing moves
    QList<double> m_shift;            // how far each row is drawn from there; empty when nothing moves
    int m_pressed = -1;               // the row under the mouse button
    QPoint m_pressPos, m_mouse;
    bool m_canDrag = true;
    bool m_dragging = false;
    bool m_dragged = false;  // since the button was pressed, even if that has been cancelled
    bool m_onlyClicked = false;    // one of several selected rows was pressed: to select only that one, or to drag them all
    QList<int> m_lifted;           // sorted, also while they settle
    QList<double> m_apart;         // how far each of them still is from its place below the one before
    int m_slot = 0;                // how many of the other rows are above them
    double m_grab = 0;             // from the top of the lifted rows to the mouse
    double m_lift = 0;             // 0 to 1, for the shadow
    int m_timer = 0;
    QElapsedTimer m_clock;
};
