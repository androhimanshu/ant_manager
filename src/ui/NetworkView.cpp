#include "NetworkView.h"

#include "PhoneModule.h"
#include "Theme.h"

#include <QEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QSet>
#include <QSysInfo>
#include <QTimer>

#include <algorithm>
#include <cmath>

using namespace Theme;

static constexpr int kGapX = 14;      // between columns on one side
static constexpr int kGapY = 22;      // between rows; also the lane for outer wires
static constexpr int kCentre = 310;   // room for the laptop and wires before adding columns
static constexpr int kCentreMin = 230;
static const QSizeF kLaptop(176, 122);
static constexpr qreal kArrowGap = 13;
static constexpr int kMaxHiddenArrows = 12;  // busy phones scrolled out of view

// ">" shapes every kArrowGap px along the wire, pointing to its end.
static QPainterPath arrowsAlong(const QPainterPath &wire, qreal shift, const QRectF &visible)
{
    QPainterPath arrows;
    qreal next = shift;  // distance to the next arrow
    const auto lines = wire.toSubpathPolygons();
    for (const QPolygonF &line : lines) {
        for (int i = 1; i < line.size(); ++i) {
            const QPointF a = line[i - 1], d = line[i] - a;
            const qreal len = std::hypot(d.x(), d.y());
            if (len <= 0)
                continue;
            const QPointF u = d / len, side(-u.y(), u.x());
            for (; next < len; next += kArrowGap) {
                const QPointF tip = a + u * next;
                if (!visible.contains(tip))
                    continue;
                arrows.moveTo(tip - u * 6 + side * 5.5);
                arrows.lineTo(tip);
                arrows.lineTo(tip - u * 6 - side * 5.5);
            }
            next -= len;
        }
    }
    return arrows;
}

// The part of a wire up to where it leaves the visible area for good. Wires to
// phones far down the list are thousands of pixels long, which is slow to draw.
static QPainterPath cutToView(const QPainterPath &wire, const QRectF &visible)
{
    QPainterPath cut;
    for (const QPolygonF &line : wire.toSubpathPolygons()) {
        for (int i = 0; i < line.size(); ++i) {
            i == 0 ? cut.moveTo(line[i]) : cut.lineTo(line[i]);
            if (!visible.contains(line[i]))
                return cut;
        }
    }
    return cut;
}

NetworkView::NetworkView(QWidget *parent) : QScrollArea(parent)
{
    m_canvas = new QWidget;
    m_canvas->setObjectName("rack");
    m_canvas->installEventFilter(this);
    setWidget(m_canvas);
    viewport()->setAutoFillBackground(false);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setMinimumWidth(2 * PhoneModule::Width + kCentreMin + 8);  // 8 = scroll bar
    // the laptop stays in the middle of the visible area
    connect(verticalScrollBar(), &QScrollBar::valueChanged, m_canvas, qOverload<>(&QWidget::update));

    m_flow = new QTimer(this);
    m_flow->setInterval(50);
    connect(m_flow, &QTimer::timeout, this, [this] {
        m_shift = std::fmod(m_shift + m_flow->interval() / 25.0, kArrowGap);
        const auto active = std::count_if(m_modules.cbegin(), m_modules.cend(),
                                          [](PhoneModule *m) { return m->showsActivity(); });
        const int interval = active > 30 ? 125 : 50;  // big groups: redraw less often
        if (active == 0)
            m_flow->stop();
        else if (m_flow->interval() != interval)
            m_flow->setInterval(interval);
        m_canvas->update(wireRegion());
    });
}

void NetworkView::setDevices(const DeviceList &devices)
{
    QSet<QString> serials;
    for (const Device &d : devices)
        serials.insert(d.serial);
    bool changed = false;
    for (auto it = m_modules.begin(); it != m_modules.end();) {
        if (serials.contains(it.key())) {
            ++it;
            continue;
        }
        m_side[0].removeOne(it.value());
        m_side[1].removeOne(it.value());
        it.value()->hide();
        it.value()->deleteLater();
        it = m_modules.erase(it);
        changed = true;
    }

    m_online = m_airplane = 0;
    bool busy = false;
    for (const Device &d : devices) {
        PhoneModule *m = m_modules.value(d.serial);
        if (!m) {
            m = new PhoneModule(d.serial, m_canvas);
            connect(m, &PhoneModule::actionRequested, this, &NetworkView::actionRequested);
            connect(m, &PhoneModule::ipCheckRequested, this, &NetworkView::ipCheckRequested);
            connect(m, &PhoneModule::touchRequested, this, &NetworkView::touchRequested);
            connect(m, &PhoneModule::loopRequested, this, &NetworkView::loopRequested);
            connect(m, &PhoneModule::loopStopRequested, this, &NetworkView::loopStopRequested);
            connect(m, &PhoneModule::personDone, this, &NetworkView::personDone);
            m_modules.insert(d.serial, m);
            m_side[m_side[1].size() < m_side[0].size()].append(m);
            m->show();
            changed = true;
        }
        m->updateFrom(d);
        m_online += d.online();
        m_airplane += d.online() && d.airplane == 1;
        busy |= m->showsActivity();
    }
    // keep both sides even after phones leave
    for (int s : {0, 1})
        while (m_side[s].size() > m_side[1 - s].size() + 1)
            m_side[1 - s].append(m_side[s].takeLast());

    if (busy && !m_flow->isActive())
        m_flow->start();  // stops itself when every phone is done
    if (changed)
        relayout();
    m_canvas->update();
}

void NetworkView::resizeEvent(QResizeEvent *e)
{
    QScrollArea::resizeEvent(e);
    relayout();
}

// Column 0 is next to the laptop, higher columns further out.
void NetworkView::relayout()
{
    const QSize view = viewport()->size();
    const int w = PhoneModule::Width, h = PhoneModule::Height;
    const int most = qMax(m_side[0].size(), m_side[1].size());
    const int maxCols = qBound(1, ((view.width() - kCentre) / 2 + kGapX) / (w + kGapX), 4);
    const int fitRows = qMax(1, view.height() / (h + kGapY));
    m_cols = qBound(1, (most + fitRows - 1) / fitRows, maxCols);

    const int rows = (most + m_cols - 1) / m_cols;
    const int width = qMax(view.width(), 2 * w + kCentreMin);
    const int height = qMax(view.height(), rows * (h + kGapY) + kGapY);
    m_canvas->resize(width, height);

    for (int s : {0, 1}) {
        const int n = m_side[s].size();
        const int sideRows = (n + m_cols - 1) / m_cols;
        const int top = (height - sideRows * (h + kGapY) + kGapY) / 2;
        for (int i = 0; i < n; ++i) {
            const int col = i % m_cols, fromEdge = (m_cols - 1 - col) * (w + kGapX);
            const int x = s == 0 ? fromEdge : width - w - fromEdge;
            m_side[s][i]->move(x, top + (i / m_cols) * (h + kGapY));
        }
    }
    m_canvas->update();
}

bool NetworkView::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_canvas && e->type() == QEvent::Paint) {
        paintMap();
        return true;
    }
    return QScrollArea::eventFilter(o, e);
}

// The visible map without the phone boxes, so moving arrows don't redraw them.
QRegion NetworkView::wireRegion() const
{
    const QRect visible(0, verticalScrollBar()->value(), m_canvas->width(), viewport()->height());
    QRegion region(visible);
    for (const PhoneModule *m : m_modules)
        if (m->geometry().intersects(visible))
            region -= m->geometry();
    return region;
}

QRectF NetworkView::laptopRect() const
{
    const qreal cy = verticalScrollBar()->value() + viewport()->height() / 2.0;
    return QRectF(QPointF((m_canvas->width() - kLaptop.width()) / 2, cy - kLaptop.height() / 2), kLaptop);
}

void NetworkView::paintMap()
{
    QPainter p(m_canvas);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF lap = laptopRect();
    const QRectF visible = QRectF(0, verticalScrollBar()->value(), m_canvas->width(), viewport()->height())
                               .adjusted(-10, -10, 10, 10);
    // Arrows to many hidden phones would only blur together (and draw slowly).
    const bool hiddenArrows = std::count_if(m_modules.cbegin(), m_modules.cend(), [&](PhoneModule *m) {
        return m->showsActivity() && !visible.intersects(m->geometry());
    }) <= kMaxHiddenArrows;

    for (int s : {0, 1}) {
        const int n = m_side[s].size();
        const qreal out = s == 0 ? -1 : 1;  // direction away from the laptop
        const qreal spread = qMin(62.0, 14.0 * (n - 1));
        for (int i = 0; i < n; ++i) {
            const PhoneModule *m = m_side[s][i];
            const QRectF g = m->geometry();
            const int col = i % m_cols;
            const qreal inner = s == 0 ? g.right() + 1 : g.left();
            const QPointF from(s == 0 ? lap.left() + 14 : lap.right() - 14,
                               lap.top() + 44 + (n > 1 ? spread * (qreal(i) / (n - 1) - 0.5) : 0));
            QPointF end(inner, g.center().y());
            QPainterPath path(from);
            if (col == 0) {
                const qreal dx = (end.x() - from.x()) * 0.55;
                path.cubicTo(from + QPointF(dx, 0), end - QPointF(dx, 0), end);
            } else {
                // outer phones: run through the gap above the row, then drop in
                const qreal edge = s == 0 ? m_side[s][i - col]->geometry().right() + 1
                                          : m_side[s][i - col]->geometry().left();
                const QPointF lane(edge, g.top() - 4 - 5 * col);
                const qreal dx = (lane.x() - from.x()) * 0.55;
                end = QPointF(inner + out * 24, g.top());
                path.cubicTo(from + QPointF(dx, 0), lane - QPointF(dx, 0), lane);
                path.lineTo(end.x() - out * 5, lane.y());
                path.quadTo(QPointF(end.x(), lane.y()), end);
            }
            if (!visible.intersects(g))
                path = cutToView(path, visible);
            const QColor c(m->linkColor());
            QPen pen(c, 2.5);
            pen.setCapStyle(Qt::FlatCap);
            const bool active = m->showsActivity() && (hiddenArrows || visible.intersects(g));
            if (active) {
                path = arrowsAlong(path, m_shift, visible);
                pen.setCapStyle(Qt::RoundCap);
                pen.setJoinStyle(Qt::MiterJoin);
            } else if (!m->isLinked()) {
                pen.setWidthF(1.5);
                pen.setDashPattern({3, 4});
            }
            p.setBrush(Qt::NoBrush);
            p.setPen(pen);
            p.drawPath(path);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawEllipse(end, 5, 5);
        }
    }
    paintLaptop(p, lap);
}

void NetworkView::paintLaptop(QPainter &p, const QRectF &r) const
{
    // lid
    const QRectF lid(r.left() + 14, r.top(), r.width() - 28, 92);
    p.setPen(QPen(QColor(PanelHi), 1.5));
    p.setBrush(QColor(Bezel));
    p.drawRoundedRect(lid, 7, 7);
    const QRectF screen = lid.adjusted(7, 7, -7, -7);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(Display));
    p.drawRoundedRect(screen, 2, 2);
    // base
    QPainterPath base;
    const qreal y = lid.bottom() + 2;
    base.moveTo(r.left() + 12, y);
    base.lineTo(r.right() - 12, y);
    base.lineTo(r.right(), y + 14);
    base.quadTo(r.right(), y + 19, r.right() - 6, y + 19);
    base.lineTo(r.left() + 6, y + 19);
    base.quadTo(r.left(), y + 19, r.left(), y + 14);
    base.closeSubpath();
    p.setPen(QPen(QColor(PanelHi), 1.5));
    p.setBrush(QColor(Theme::Panel));
    p.drawPath(base);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(PanelLo));
    p.drawRoundedRect(QRectF(r.center().x() - 20, y + 4, 40, 6), 2, 2);

    // screen: what is connected right now
    const QRectF line1(screen.left(), screen.top() + 12, screen.width(), 26);
    const QRectF line2(screen.left(), screen.top() + 42, screen.width(), 18);
    p.setPen(QColor(Legend));
    p.setFont(legendFont(15, true, 0.3));
    p.drawText(line1, Qt::AlignCenter, QString("%1 online").arg(m_online));
    p.setFont(legendFont(11, false, 0));
    p.setPen(QColor(m_airplane ? Red : LegendDim));
    p.drawText(line2, Qt::AlignCenter, QString("%1 in airplane").arg(m_airplane));

    p.setPen(QColor(LegendDim));
    p.setFont(legendFont(11, false, 0.2));
    const QRectF name(r.left() - 10, r.bottom() + 2, r.width() + 20, 18);
    p.drawText(name, Qt::AlignCenter,
               p.fontMetrics().elidedText(QSysInfo::machineHostName(), Qt::ElideRight, int(name.width())));
}
