#include "StepList.h"

#include "Theme.h"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QStyle>

#include <algorithm>
#include <cmath>
#include <utility>

static constexpr double kSlideMs = 55;  // the time in which a row covers about two thirds of its way
static constexpr int kEdge = 28;        // near the top and bottom, dragging scrolls
static constexpr double kScrollSpeed = 0.5;  // pixels per ms, at the very edge

StepList::StepList(QWidget *parent) : QListWidget(parent)
{
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    // Rows that come or go while dragging, such as with Ctrl+D, end it.
    connect(model(), &QAbstractItemModel::modelReset, this, &StepList::reset);
    connect(model(), &QAbstractItemModel::rowsInserted, this, &StepList::reset);
    connect(model(), &QAbstractItemModel::rowsRemoved, this, &StepList::reset);
}

// The model outlives this part of the list, and reports its rows going.
StepList::~StepList() { disconnect(model(), nullptr, this, nullptr); }

void StepList::setCanDrag(bool on)
{
    m_canDrag = on;
    if (!on)
        reset();
}

QList<int> StepList::selectedRows() const
{
    QList<int> rows;
    for (const QModelIndex &i : selectionModel()->selectedRows())
        rows << i.row();
    std::sort(rows.begin(), rows.end());
    return rows;
}

double StepList::scrolled() const { return verticalScrollBar()->value(); }

void StepList::mousePressEvent(QMouseEvent *e)
{
    if (m_dragging)
        return;
    reset();
    m_dragged = false;
    m_pressPos = e->position().toPoint();
    const int pressed = e->button() == Qt::LeftButton ? row(itemAt(m_pressPos)) : -1;
    const QList<int> selected = selectedRows();
    m_onlyClicked = e->modifiers() == Qt::NoModifier && selected.size() > 1 && selected.contains(pressed);
    if (!m_onlyClicked)
        QListWidget::mousePressEvent(e);
    m_pressed = pressed;
}

void StepList::mouseMoveEvent(QMouseEvent *e)
{
    if (!(e->buttons() & Qt::LeftButton)) {
        if (m_dragging)
            endDrag(false);  // the release went elsewhere
        return QListWidget::mouseMoveEvent(e);
    }
    // Not for the list, which would select each row on the way.
    m_mouse = e->position().toPoint();
    if (m_canDrag && !m_dragging && m_pressed >= 0 && m_pressed < count()
        && (m_mouse - m_pressPos).manhattanLength() >= QApplication::startDragDistance())
        startDrag();
    if (m_dragging)
        updateSlot();
}

void StepList::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        if (m_dragging) {
            m_mouse = e->position().toPoint();
            updateSlot();
            endDrag(true);
        }
        const int clicked = std::exchange(m_onlyClicked, false) && !m_dragged ? m_pressed : -1;
        m_pressed = -1;
        if (m_dragged)  // or the list would select the row under the mouse
            return setState(NoState);
        if (clicked >= 0 && clicked < count())
            return setCurrentRow(clicked);
    }
    QListWidget::mouseReleaseEvent(e);
}

void StepList::keyPressEvent(QKeyEvent *e)
{
    if (m_dragging && e->key() == Qt::Key_Escape)
        return endDrag(false);
    if (m_dragging)
        return;
    QListWidget::keyPressEvent(e);
}

void StepList::focusOutEvent(QFocusEvent *e)
{
    if (m_dragging)
        endDrag(false);
    QListWidget::focusOutEvent(e);
}

void StepList::hideEvent(QHideEvent *e)
{
    reset();
    QListWidget::hideEvent(e);
}

void StepList::startDrag()
{
    m_tops.clear();
    m_heights.clear();
    for (int i = 0; i < count(); ++i) {
        const QRect r = visualItemRect(item(i));
        m_tops << r.top() + scrolled();
        m_heights << r.height();
    }
    const QList<int> selected = selectedRows();
    m_lifted = selected.contains(m_pressed) ? selected : QList<int>{m_pressed};
    if (movedWith)
        m_lifted = movedWith(m_lifted);
    m_shift = QList<double>(count(), 0);
    m_apart = QList<double>(m_lifted.size(), 0);
    m_grab = m_pressPos.y() + scrolled() - m_tops[m_pressed];
    for (int i = 0; m_lifted[i] != m_pressed; ++i)
        m_grab += m_heights[m_lifted[i]];
    // They start where they are, and gather from there.
    const QPoint mouse = std::exchange(m_mouse, m_pressPos);
    double place = liftedTop();
    for (int i = 0; i < m_lifted.size(); ++i) {
        m_apart[i] = m_tops[m_lifted[i]] - place;
        place += m_heights[m_lifted[i]];
    }
    m_mouse = mouse;
    m_lift = 0;
    m_dragging = m_dragged = true;
    viewport()->setCursor(Qt::ClosedHandCursor);
    animate();
}

void StepList::endDrag(bool move)
{
    const int from = m_pressed, slot = m_slot;
    const QList<int> rows = m_lifted;
    m_dragging = false;
    m_pressed = -1;
    viewport()->unsetCursor();
    bool same = true;  // they are where they were
    for (int i = 0; i < rows.size(); ++i)
        same = same && rows[i] == slot + i;
    if (!move || same)
        return animate();  // back to where they were

    // Move the steps now, and let the new rows slide on from where the old ones are drawn.
    QList<double> drawn;
    for (int i = 0; i < m_tops.size(); ++i)
        drawn << m_tops[i] + m_shift[i];
    QList<double> lifted;
    for (int i = int(rows.size()) - 1; i >= 0; --i)
        lifted.prepend(drawn.takeAt(rows[i]));
    for (int i = 0; i < lifted.size(); ++i)
        drawn.insert(slot + i, lifted[i]);
    const double lift = m_lift;
    const int scroll = verticalScrollBar()->value();
    onMove(rows, from, slot);
    if (count() != drawn.size())
        return reset();
    doItemsLayout();
    verticalScrollBar()->setValue(scroll);

    m_tops.clear();
    m_heights.clear();
    m_shift.clear();
    for (int i = 0; i < count(); ++i) {
        const QRect r = visualItemRect(item(i));
        m_tops << r.top() + scrolled();
        m_heights << r.height();
        m_shift << drawn[i] - m_tops[i];
    }
    m_lifted.clear();
    for (int i = 0; i < rows.size(); ++i)
        m_lifted << slot + i;
    m_lift = lift;
    animate();
}

void StepList::reset()
{
    if (m_timer)
        killTimer(m_timer);
    m_timer = 0;
    m_dragging = false;
    m_pressed = -1;
    m_shift.clear();
    viewport()->unsetCursor();
    viewport()->update();
}

double StepList::slotTop() const
{
    double top = m_tops.value(0);
    for (int i = 0, above = 0; i < m_tops.size() && above < m_slot; ++i) {
        if (isLifted(i))
            continue;
        top += m_heights[i];
        ++above;
    }
    return top;
}

double StepList::liftedHeight() const
{
    double height = 0;
    for (int i : m_lifted)
        height += m_heights[i];
    return height;
}

double StepList::liftedTop() const
{
    const double end = m_tops.last() + m_heights.last() - liftedHeight();
    return qBound(m_tops.first(), m_mouse.y() + scrolled() - m_grab, qMax(m_tops.first(), end));
}

// They stay with the mouse, without a delay.
void StepList::placeLifted()
{
    double place = liftedTop();
    for (int i = 0; i < m_lifted.size(); ++i) {
        const int row = m_lifted[i];
        m_shift[row] = place + m_apart[i] - m_tops[row];
        place += m_heights[row];
    }
}

void StepList::updateSlot()
{
    const double top = liftedTop();

    // The nearest place between the others.
    m_slot = 0;
    double place = m_tops.first();
    for (int i = 0; i < m_tops.size(); ++i) {
        if (isLifted(i))
            continue;
        if (top < place + m_heights[i] / 2)
            break;
        place += m_heights[i];
        ++m_slot;
    }
    placeLifted();
    viewport()->update();
}

void StepList::animate()
{
    m_clock.start();
    if (!m_timer)
        m_timer = startTimer(1000 / 60, Qt::PreciseTimer);
    viewport()->update();
}

void StepList::timerEvent(QTimerEvent *e)
{
    if (e->timerId() != m_timer)
        return QListWidget::timerEvent(e);
    const double ms = qMin<qint64>(m_clock.restart(), 100);
    // Desktops can have animations turned off.
    const bool still = !style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, this);
    const double part = still ? 1 : 1 - std::exp(-ms / kSlideMs);

    if (m_dragging) {
        const int y = m_mouse.y(), bottom = viewport()->height();
        const double near = y < kEdge ? y - kEdge : y > bottom - kEdge ? y - (bottom - kEdge) : 0;
        if (near != 0) {
            const double by = qBound(-1.0, near / kEdge, 1.0) * kScrollSpeed * ms;
            verticalScrollBar()->setValue(verticalScrollBar()->value() + int(by < 0 ? std::floor(by) : std::ceil(by)));
        }
        for (double &apart : m_apart)
            apart = std::abs(apart) < 0.5 ? 0 : apart * (1 - part);
        updateSlot();
    }

    const double block = liftedHeight();
    bool moving = false;
    double top = m_tops.first();
    for (int i = 0, above = 0; i < m_tops.size(); ++i) {
        double target = 0;  // once they are dropped, each row goes to its place
        if (m_dragging) {
            if (isLifted(i))
                continue;
            target = top + (above >= m_slot ? block : 0) - m_tops[i];
            top += m_heights[i];
            ++above;
        }
        m_shift[i] += (target - m_shift[i]) * part;
        if (std::abs(target - m_shift[i]) < 0.5)
            m_shift[i] = target;
        else
            moving = true;
    }
    m_lift += ((m_dragging ? 1 : 0) - m_lift) * part;
    if (!m_dragging && !moving && m_lift < 0.02)
        return reset();
    viewport()->update();
}

void StepList::paintEvent(QPaintEvent *e)
{
    if (m_shift.isEmpty() || m_shift.size() != count())
        return QListWidget::paintEvent(e);

    QPainter p(viewport());
    p.setRenderHint(QPainter::Antialiasing);
    QStyleOptionViewItem option;
    initViewItemOption(&option);
    const double scroll = scrolled(), width = viewport()->width();
    auto rowRect = [&](int i) { return QRectF(0, m_tops[i] + m_shift[i] - scroll, width, m_heights[i]); };
    auto draw = [&](int i) {
        const QRectF r = rowRect(i);
        if (!r.intersects(QRectF(viewport()->rect())))
            return;
        option.rect = QRect(0, 0, int(width), int(m_heights[i]));
        option.state.setFlag(QStyle::State_Selected, item(i)->isSelected());
        p.save();
        p.translate(r.topLeft());
        itemDelegate()->paint(&p, option, model()->index(i, 0));
        p.restore();
    };

    QList<QRectF> blocks;  // of lifted rows. They can still be apart
    for (int i : m_lifted) {
        const QRectF r = rowRect(i);
        if (!blocks.isEmpty() && std::abs(blocks.last().bottom() - r.top()) < 1)
            blocks.last() |= r;
        else
            blocks << r;
    }
    if (m_dragging) {  // the place it would land in
        QColor line(Theme::Cyan);
        line.setAlphaF(0.55 * m_lift);
        p.setPen(QPen(line, 1, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(0, slotTop() - scroll, width, liftedHeight()).adjusted(3, 3, -3, -3), 3, 3);
    }
    for (int i = 0; i < count(); ++i)
        if (!isLifted(i))
            draw(i);

    // The lifted rows go on top, on a lighter ground with a glow, as a shadow would not show on black.
    const QColor from(Theme::Display), to(Theme::Cabin);
    auto mix = [&](int a, int b) { return int(a + (b - a) * m_lift); };
    p.setPen(Qt::NoPen);
    for (const QRectF &block : std::as_const(blocks)) {
        for (int i = 5; i > 0; --i) {
            QColor glow(Theme::Cyan);
            glow.setAlphaF(0.05 * m_lift);
            p.setBrush(glow);
            p.drawRoundedRect(block.adjusted(0, -i, 0, i), 4, 4);
        }
        p.setBrush(QColor(mix(from.red(), to.red()), mix(from.green(), to.green()), mix(from.blue(), to.blue())));
        p.drawRoundedRect(block, 3, 3);
    }
    for (int i : m_lifted)
        draw(i);
    QColor edge(Theme::Cyan);
    edge.setAlphaF(m_lift);
    p.setPen(QPen(edge, 1.5));
    p.setBrush(Qt::NoBrush);
    for (const QRectF &block : std::as_const(blocks))
        p.drawRoundedRect(block.adjusted(1, 1, -1, -1), 3, 3);
}
