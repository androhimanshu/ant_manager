#include "StepDelegate.h"

#include "BlockPicker.h"
#include "Theme.h"

#include <QPainter>
#include <QPainterPath>

using namespace Theme;

static constexpr int kHeight = 36, kIndent = 20;

QSize StepDelegate::sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const { return {100, kHeight}; }

// The shapes differ too, so that colour is not the only cue.
void StepDelegate::drawMark(QPainter *p, const QRectF &box, State state)
{
    const QPointF c = box.center();
    auto lines = [&](const QString &color, std::initializer_list<QPointF> points) {
        QPolygonF shape;
        for (const QPointF &q : points)
            shape << c + q;
        p->setPen(QPen(QColor(color), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        p->drawPolyline(shape);
    };
    switch (state) {
    case Running:
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(Green));
        p->drawPolygon(QPolygonF({c + QPointF(-4, -6), c + QPointF(6, 0), c + QPointF(-4, 6)}));
        break;
    case Done:
    case Yes:
        lines(Green, {{-5, 0}, {-1.5, 4}, {5, -4}});
        break;
    case No:
        lines(LegendDim, {{-1, -5}, {-1, 1}, {5, 1}});  // goes on at the Else
        lines(LegendDim, {{2, -2}, {5, 1}, {2, 4}});
        break;
    case Skipped:
        lines(Amber, {{-5, 0}, {5, 0}});
        break;
    case Failed:
        lines(Amber, {{-4, -4}, {4, 4}});
        lines(Amber, {{-4, 4}, {4, -4}});
        break;
    case Stopped:
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(LegendDim));
        p->drawRect(QRectF(c.x() - 4, c.y() - 4, 8, 8));
        break;
    case Idle:
    case Todo:
        break;
    }
}

void StepDelegate::paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const auto state = State(index.data(StateRole).toInt());
    const int depth = index.data(DepthRole).toInt();
    const bool problem = index.data(ProblemRole).toBool(), block = index.data(BlockRole).toBool();
    const bool selected = option.state & QStyle::State_Selected;
    const QRect r = option.rect;

    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    if (state == Running) {
        p->fillRect(r, QColor("#123A26"));
        p->fillRect(QRect(r.left(), r.top(), 4, r.height()), QColor(Green));
    } else if (state == Failed) {
        p->fillRect(r, QColor("#3A2A0E"));
        p->fillRect(QRect(r.left(), r.top(), 4, r.height()), QColor(Amber));
    } else if (selected) {
        p->fillRect(r, QColor("#1B2C35"));
    }
    if (selected) {
        p->setPen(QPen(QColor(Cyan), 1.5));
        p->setBrush(Qt::NoBrush);
        p->drawRoundedRect(QRectF(r).adjusted(1, 1, -1, -1), 3, 3);
    }

    int x = r.left() + 8;
    p->setFont(monoFont(11));
    p->setPen(QColor(state == Running ? Green : Theme::PanelHi));
    p->drawText(QRect(x, r.top(), 24, r.height()), Qt::AlignRight | Qt::AlignVCenter, QString::number(index.row() + 1));
    x += 30;
    drawMark(p, QRectF(x, r.top(), 18, r.height()), state);
    // A brief pulse when the state just changed.
    const qreal flash = index.data(FlashRole).toReal();
    if (flash > 0) {
        const QColor flashColor = state == Running ? QColor(Green) : QColor(Amber);
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(flashColor.red(), flashColor.green(), flashColor.blue(), int(90 * flash)));
        p->drawEllipse(QRectF(x + 9 - 6 * flash, r.top() + 9 - 6 * flash, 12 * flash, 12 * flash));
    }
    x += 26;
    p->setPen(QPen(QColor(PanelLo), 1));
    for (int i = 0; i < depth; ++i, x += kIndent)
        p->drawLine(x + 9, r.top(), x + 9, r.bottom());
    const QString color = problem ? Amber : state == Running ? Green : state == Todo ? Theme::PanelHi : block ? Cyan : LegendDim;
    if (const int group = index.data(GroupRole).toInt(); group >= 0) {
        BlockPicker::drawIcon(p, QRectF(x, r.top(), 18, r.height()), BlockPicker::Group(group), QColor(color));
        x += 28;
    }

    int right = r.right() - 10;
    const QString detail = index.data(DetailRole).toString();
    if (!detail.isEmpty()) {
        p->setFont(monoFont(11));
        p->setPen(QColor(state == Running ? Green : problem || state == Failed || state == Skipped ? Amber : LegendDim));
        const int w = p->fontMetrics().horizontalAdvance(detail);
        p->drawText(QRect(right - w, r.top(), w, r.height()), Qt::AlignVCenter, detail);
        right -= w + 12;
    }
    QFont font(Sans);
    font.setPixelSize(13);
    font.setBold(state == Running || block);
    p->setFont(font);
    p->setPen(QColor(problem ? Amber : state == Todo ? LegendDim : block && state != Running ? Cyan : Legend));
    p->drawText(QRect(x, r.top(), right - x, r.height()), Qt::AlignVCenter,
                p->fontMetrics().elidedText(index.data().toString(), Qt::ElideRight, right - x));
    p->restore();
}
