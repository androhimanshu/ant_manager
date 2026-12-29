#include "BlockPicker.h"

#include "Theme.h"
#include "Widgets.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <iterator>

using namespace Theme;

static const char *const kGroupNames[] = {"Page", "Touch and typing", "Wait", "Tabs", "If", "Values", "This computer", "Loop"};
static_assert(std::size(kGroupNames) == BlockPicker::GroupCount);

const QList<BlockPicker::Block> &BlockPicker::blocks()
{
    static const QList<Block> list = {
        {"open", Page, "Open an address", "Opens a page and waits until it is there"},
        {"open_random", Page, "Open a random address", "Opens one address from a list"},
        {"pick", Touch, "Tap something on the screen…", "Choose it on a picture of the phone"},
        {"tap", Touch, "Tap text", "Finds a button or link by its text, and scrolls to it"},
        {"tap_element", Touch, "Tap an element by ID", "For things without a text, or one of many"},
        {"tap_area", Touch, "Tap an area", "At a different, random point each time"},
        {"tap_at", Touch, "Tap coordinates", "Always at the same point"},
        {"swipe", Touch, "Swipe", "Scrolls the page up or down"},
        {"type", Touch, "Type", "Writes into the field that has the focus"},
        {"key", Touch, "Press a key", "Back or Enter"},
        {"wait", Wait, "Wait", "For some seconds"},
        {"wait_page", Wait, "Wait for a page", "Until the address has a text"},
        {"wait_text", Wait, "Wait for text", "Until the page shows it"},
        {"wait_battery", Wait, "Wait for the battery", "Until it has reached a level"},
        {"wait_captcha", Wait, "Wait for a person at a CAPTCHA", "Until someone has completed it on the phone"},
        {"tab", Tabs, "Switch to a tab", "By its address, title, number or ID"},
        {"close_tab", Tabs, "Close a tab", "By its address, title, number or ID"},
        {"close_open_tab", Tabs, "Close the open tab", "The one that the phone shows"},
        {"name_tab", Tabs, "Give the open tab an ID", "To find it again later"},
        {"if", If, "If / else", "Does different steps, depending on a condition"},
        {"if_site", If, "If the site is in a list", "The open page is on one of these sites"},
        {"if_not_site", If, "If the site is not in a list", "The open page is on any other site"},
        {"if_element", If, "If an element ID appears", "Also for things without a text"},
        {"if_equal", If, "If a variable is equal to", "Compares it with a value"},
        {"if_not_equal", If, "If a variable is not equal to", "Compares it with a value"},
        {"if_tab", If, "If a tab is open", "It exists, by its address, title, number or ID"},
        {"if_not_tab", If, "If a tab is not open", "It doesn't exist, by its address, title, number or ID"},
        {"if_battery", If, "If the battery is low", "Below a level that you choose"},
        {"if_captcha", If, "If a CAPTCHA appears", "Then waits for a person"},
        {"set", Values, "Set a variable", "From a text, a list, the page or a command"},
        {"store_ip", Values, "Store IP", "Adds the phone's public IP to the IP history"},
        {"command", Computer, "Run a command", "On this computer, not on the phone"},
        {"sound", Computer, "Play a sound", "On this computer"},
        {"loop", Flow, "Run another loop", "And goes on when that has finished"},
        {"rerun", Flow, "Rerun the loop", "Starts again from the first step"},
        {"stop", Flow, "Stop the loop", "Ends it here"},
    };
    return list;
}

BlockPicker::Group BlockPicker::groupOf(const QString &type)
{
    for (const Block &b : blocks())
        if (type == QLatin1String(b.kind))
            return b.group;
    return If;  // else, end_if
}

void BlockPicker::drawIcon(QPainter *p, const QRectF &box, Group group, const QColor &color)
{
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->translate(box.center());
    p->setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->setBrush(Qt::NoBrush);
    const QPointF middle;
    switch (group) {
    case Page:  // a globe
        p->drawEllipse(middle, 6.5, 6.5);
        p->drawEllipse(middle, 2.8, 6.5);
        p->drawLine(QPointF(-6.5, 0), QPointF(6.5, 0));
        break;
    case Touch:  // where a finger was
        p->drawEllipse(middle, 6.5, 6.5);
        p->setBrush(color);
        p->drawEllipse(middle, 2, 2);
        break;
    case Wait:  // a clock
        p->drawEllipse(middle, 6.5, 6.5);
        p->drawPolyline(QPolygonF({{0, -3.5}, {0, 0.5}, {3, 2}}));
        break;
    case Tabs:
        p->drawPolyline(QPolygonF({{-2.5, -3}, {-2.5, -6}, {6.5, -6}, {6.5, 2.5}, {3.5, 2.5}}));
        p->drawRoundedRect(QRectF(-6.5, -2.5, 9.5, 8.5), 1, 1);
        break;
    case If:
        p->drawPolygon(QPolygonF({{0, -6.5}, {6.5, 0}, {0, 6.5}, {-6.5, 0}}));
        break;
    case Values:  // braces
        for (const int side : {-1, 1})
            p->drawPolyline(QPolygonF({{side * 2.5, -6}, {side * 4.5, -5}, {side * 4.5, -1.5}, {side * 6.5, 0},
                                       {side * 4.5, 1.5}, {side * 4.5, 5}, {side * 2.5, 6}}));
        break;
    case Computer:  // a terminal
        p->drawRoundedRect(QRectF(-7, -6, 14, 12), 1.5, 1.5);
        p->drawPolyline(QPolygonF({{-4, -2.5}, {-1.5, 0}, {-4, 2.5}}));
        p->drawLine(QPointF(0.5, 2.5), QPointF(3.5, 2.5));
        break;
    case Flow:  // a round arrow
        p->drawArc(QRectF(-6, -6, 12, 12), 60 * 16, 290 * 16);
        p->drawPolyline(QPolygonF({{3.5, -1.5}, {6, 1}, {8, -2}}));
        break;
    case GroupCount:
        break;
    }
    p->restore();
}

namespace {
enum Role { KindRole = Qt::UserRole + 1, HintRole, GroupRole };  // a heading has no kind

class BlockDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const override
    {
        return {100, index.data(KindRole).toString().isEmpty() ? 32 : 46};
    }
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const QRect r = option.rect;
        const auto group = BlockPicker::Group(index.data(GroupRole).toInt());
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (index.data(KindRole).toString().isEmpty()) {
            p->setFont(legendFont(10));
            p->setPen(QColor(LegendDim));
            p->drawText(r.adjusted(12, 6, -8, 0), Qt::AlignVCenter, index.data().toString().toUpper());
            p->restore();
            return;
        }
        const bool selected = option.state & QStyle::State_Selected, hover = option.state & QStyle::State_MouseOver;
        if (selected || hover) {
            p->setPen(selected ? QPen(QColor(Cyan), 1.5) : QPen(Qt::NoPen));
            p->setBrush(QColor(selected ? "#1B2C35" : "#12181C"));
            p->drawRoundedRect(QRectF(r).adjusted(3, 1, -3, -1), 3, 3);
        }
        BlockPicker::drawIcon(p, QRectF(r.left() + 14, r.top(), 18, r.height()), group, QColor(selected ? Cyan : LegendDim));
        const int x = r.left() + 46, width = r.right() - 12 - x;
        auto line = [&](int top, int px, bool bold, const QString &color, const QString &text) {
            QFont f(Sans);
            f.setPixelSize(px);
            f.setBold(bold);
            p->setFont(f);
            p->setPen(QColor(color));
            p->drawText(QRect(x, r.top() + top, width, 18), Qt::AlignVCenter, p->fontMetrics().elidedText(text, Qt::ElideRight, width));
        };
        line(5, 13, true, Legend, index.data().toString());
        line(23, 11, false, LegendDim, index.data(HintRole).toString());
        p->restore();
    }
};
} // namespace

BlockPicker::BlockPicker(QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Add step");
    const QSize room = screen()->availableSize();
    resize(qMin(620, room.width() - 40), qMin(600, room.height() - 80));
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(12);
    m_search = new QLineEdit;
    m_search->setPlaceholderText("Search, such as tab or wait");
    m_search->setClearButtonEnabled(true);
    m_search->installEventFilter(this);
    lay->addWidget(m_search);

    auto *row = new QHBoxLayout;
    row->setSpacing(12);
    m_groups = new QListWidget;
    m_groups->setObjectName("loops");
    m_groups->setFixedWidth(160);
    m_groups->setFocusPolicy(Qt::NoFocus);
    m_groups->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_groups->addItem("All");
    for (const char *name : kGroupNames)
        m_groups->addItem(name);
    m_groups->setCurrentRow(0);
    row->addWidget(m_groups);
    m_list = new QListWidget;
    m_list->setObjectName("steps");
    m_list->setItemDelegate(new BlockDelegate(m_list));
    m_list->setMouseTracking(true);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_none = new QLabel("No step has these words.");
    m_none->setAlignment(Qt::AlignCenter);
    m_none->setStyleSheet("color: " + LegendDim + ";");
    (new QVBoxLayout(m_list->viewport()))->addWidget(m_none);
    row->addWidget(m_list, 1);
    lay->addLayout(row, 1);

    auto *bottom = new QHBoxLayout;
    auto *hint = new QLabel("Click a step to add it below the selected one.");
    hint->setStyleSheet("color: " + LegendDim + ";");
    bottom->addWidget(hint, 1);
    auto *cancel = new QPushButton("CANCEL");
    cancel->setAutoDefault(false);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    bottom->addWidget(cancel);
    lay->addLayout(bottom);

    connect(m_groups, &QListWidget::currentRowChanged, this, [this] {
        const QSignalBlocker b(m_search);
        m_search->clear();
        fill();
    });
    connect(m_search, &QLineEdit::textChanged, this, [this] {  // it looks in all of them
        const QSignalBlocker b(m_groups);
        m_groups->setCurrentRow(0);
        fill();
    });
    connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (item->flags() & Qt::ItemIsSelectable)
            accept();
    });
    fill();
    m_search->setFocus();
}

void BlockPicker::fill()
{
    static const QRegularExpression space("\\s+");
    const QStringList words = m_search->text().split(space, Qt::SkipEmptyParts);
    const int only = m_groups->currentRow() - 1;
    m_list->clear();
    int heading = -1;
    // Those with the words in their name first.
    QList<const Block *> named, others;
    for (const Block &b : blocks()) {
        const QString name = b.name, all = name + ' ' + b.hint + ' ' + kGroupNames[b.group];
        const auto has = [&](const QString &text) {
            return std::all_of(words.begin(), words.end(), [&](const QString &w) { return text.contains(w, Qt::CaseInsensitive); });
        };
        if ((only < 0 || only == b.group) && has(all))
            (has(name) ? named : others) << &b;
    }
    for (const Block *b : named + others) {
        if (words.isEmpty() && only < 0 && b->group != heading) {
            heading = b->group;
            auto *h = new QListWidgetItem(kGroupNames[heading], m_list);
            h->setFlags(Qt::NoItemFlags);
        }
        auto *item = new QListWidgetItem(b->name, m_list);
        item->setData(KindRole, QString(b->kind));
        item->setData(HintRole, QString(b->hint));
        item->setData(GroupRole, int(b->group));
    }
    m_none->setVisible(m_list->count() == 0);
    for (int i = 0; i < m_list->count() && m_list->currentRow() < 0; ++i)
        if (m_list->item(i)->flags() & Qt::ItemIsSelectable)
            m_list->setCurrentRow(i);
    m_list->verticalScrollBar()->setValue(0);
}

// The arrow keys move in the list while the search field has the focus.
bool BlockPicker::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_search && e->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(e)->key();
        if (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp || key == Qt::Key_PageDown) {
            QCoreApplication::sendEvent(m_list, e);
            return true;
        }
    }
    return QDialog::eventFilter(o, e);
}

void BlockPicker::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter)
        return accept();
    QDialog::keyPressEvent(e);
}

bool BlockPicker::choose(const QString &name)
{
    for (int i = 0; i < m_list->count(); ++i)
        if (m_list->item(i)->text() == name && m_list->item(i)->flags() & Qt::ItemIsSelectable) {
            m_list->setCurrentRow(i);
            accept();
            return true;
        }
    return false;
}

void BlockPicker::accept()
{
    const QListWidgetItem *item = m_list->currentItem();
    if (!item)
        return;
    const QString kind = item->data(KindRole).toString();
    QDialog::accept();
    emit chosen(kind);
}
