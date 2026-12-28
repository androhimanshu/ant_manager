#include "ScreenPicker.h"

#include "../DeviceManager.h"
#include "PhoneChooser.h"
#include "Theme.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <utility>

using namespace Theme;

static constexpr int kMaxName = 80;  // Chromium cuts longer ones and adds "..."

// ------------------------------------------------------------- the screen
PhoneScreen::PhoneScreen(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setMinimumSize(260, 400);
    setCursor(Qt::CrossCursor);
}

void PhoneScreen::setTouching(bool on)
{
    m_canTouch = on;
    m_pressed = m_drawing = m_swiping = false;
    setCursor(on ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
}

void PhoneScreen::setPicture(const QPixmap &picture, QSize screen)
{
    m_picture = picture;
    m_size = screen.isEmpty() ? picture.size() : screen;
    update();
}

void PhoneScreen::setElements(const QJsonArray &elements)
{
    m_areas.clear();
    m_names.clear();
    m_hovered = m_chosen = -1;
    for (const QJsonValue &v : elements) {
        QList<QRect> areas;
        for (const QJsonValue &a : v["areas"].toArray())
            areas << QRect(QPoint(a["left"].toInt(), a["top"].toInt()), QPoint(a["right"].toInt() - 1, a["bottom"].toInt() - 1));
        m_areas << areas;
        m_names << v["name"].toString();
    }
    update();
}

void PhoneScreen::setFrame(const QRect &area)
{
    m_chosen = -1;
    m_point = {};
    m_frame = area;
    update();
}

void PhoneScreen::setChosen(int element, QPoint point)
{
    m_frame = {};
    m_chosen = element;
    m_point = point;
    update();
}

QRectF PhoneScreen::shown() const
{
    if (m_picture.isNull())
        return {};
    const QSizeF size = QSizeF(m_size).scaled(this->size(), Qt::KeepAspectRatio);
    return {QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size};
}

QPointF PhoneScreen::inside(QPointF p) const
{
    const QRectF r = shown().adjusted(0, 0, -0.01, -0.01);
    return {qBound(r.left(), p.x(), r.right()), qBound(r.top(), p.y(), r.bottom())};
}

QPoint PhoneScreen::toPhone(QPointF p) const
{
    const QRectF r = shown();
    if (!r.contains(p))
        return {-1, -1};
    const double scale = m_size.width() / r.width();
    return {qMin(int((p.x() - r.x()) * scale), m_size.width() - 1), qMin(int((p.y() - r.y()) * scale), m_size.height() - 1)};
}

QRectF PhoneScreen::toWidget(const QRect &a) const
{
    const QRectF r = shown();
    const double scale = r.width() / qMax(1, m_size.width());
    return {r.x() + a.x() * scale, r.y() + a.y() * scale, a.width() * scale, a.height() * scale};
}

// The smallest one there, as a button can be inside a bigger one.
int PhoneScreen::elementAt(QPoint p) const
{
    int best = -1;
    qint64 size = 0;
    for (int i = 0; i < m_areas.size(); ++i)
        for (const QRect &a : m_areas[i]) {
            const qint64 s = qint64(a.width()) * a.height();
            if (a.contains(p) && (best < 0 || s < size)) {
                best = i;
                size = s;
            }
        }
    return best;
}

void PhoneScreen::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QRectF r = shown();
    if (r.isEmpty()) {
        p.setPen(QColor(LegendDim));
        p.drawText(rect(), Qt::AlignCenter, "Reading the screen…");
        return;
    }
    p.drawPixmap(r, m_picture, QRectF(m_picture.rect()));
    p.setClipRect(r);
    for (int i = 0; i < m_areas.size(); ++i) {
        const QColor color(i == m_chosen ? Green : Cyan);
        for (const QRect &a : m_areas[i]) {
            QColor fill = color;
            fill.setAlpha(i == m_chosen ? 70 : i == m_hovered ? 60 : 0);
            p.setPen(QPen(color, i == m_chosen || i == m_hovered ? 2.5 : 1.2));
            p.setBrush(fill);
            p.drawRoundedRect(toWidget(a).adjusted(1, 1, -1, -1), 3, 3);
        }
    }
    if (m_frame.isValid()) {
        QColor fill(Green);
        fill.setAlpha(70);
        p.setPen(QPen(QColor(Green), 2.5));
        p.setBrush(fill);
        p.drawRect(toWidget(m_frame));
    }
    if (m_swiping) {
        p.setPen(QPen(QColor(Green), 3, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(m_start, m_end);
        p.setBrush(QColor(Green));
        p.drawEllipse(m_end, 5, 5);
    }
    if (m_chosen < 0 && !m_point.isNull()) {  // a cross at the point
        const QPointF c = toWidget(QRect(m_point, QSize(1, 1))).center();
        for (const auto &[color, width] : {std::pair{QColor(Qt::black), 4.0}, std::pair{QColor(Green), 2.0}}) {
            p.setPen(QPen(color, width));
            p.drawLine(c - QPointF(9, 0), c + QPointF(9, 0));
            p.drawLine(c - QPointF(0, 9), c + QPointF(0, 9));
        }
    }
}

void PhoneScreen::mousePressEvent(QMouseEvent *e)
{
    if (!m_canTouch || e->button() != Qt::LeftButton || toPhone(e->position()).x() < 0)
        return;
    m_pressed = true;
    m_drawing = false;
    m_start = e->position();
}

void PhoneScreen::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || !m_pressed)
        return;
    m_pressed = false;
    if (m_drawing) {
        m_drawing = false;
        emit drawn(m_frame);
        return;
    }
    const QPoint p = toPhone(m_start);
    if (std::exchange(m_swiping, false)) {
        update();
        const QPoint to = toPhone(inside(e->position()));
        if (to != p)
            emit swiped(p, to);
        return;
    }
    emit clicked(elementAt(p), p);
}

void PhoneScreen::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton && toPhone(e->position()).x() >= 0)
        emit doubleClicked();
}

void PhoneScreen::mouseMoveEvent(QMouseEvent *e)
{
    if (m_pressed && m_canDraw && (m_drawing || (e->position() - m_start).manhattanLength() > 8)) {
        m_drawing = true;
        m_hovered = -1;
        const QPoint a = toPhone(m_start), b = toPhone(inside(e->position()));
        setFrame(QRect(QPoint(qMin(a.x(), b.x()), qMin(a.y(), b.y())), QPoint(qMax(a.x(), b.x()), qMax(a.y(), b.y()))));
        return;
    }
    if (m_pressed && m_canSwipe && (m_swiping || (e->position() - m_start).manhattanLength() > 8)) {
        m_swiping = true;
        m_end = inside(e->position());
        update();
        return;
    }
    const QPoint p = toPhone(e->position());
    const int over = p.x() < 0 ? -1 : elementAt(p);
    if (over == m_hovered)
        return;
    m_hovered = over;
    setToolTip(over < 0 ? QString() : m_names[over].toHtmlEscaped());
    update();
}

void PhoneScreen::wheelEvent(QWheelEvent *e)
{
    const QPoint p = toPhone(e->position());
    if (!m_canSwipe || !m_canTouch || p.x() < 0 || e->angleDelta().y() == 0)
        return e->ignore();
    e->accept();
    emit wheeled(p, e->angleDelta().y());
}

void PhoneScreen::leaveEvent(QEvent *)
{
    m_hovered = -1;
    update();
}

// ------------------------------------------------------------- the dialog
ScreenPicker::ScreenPicker(DeviceManager *manager, const QString &serial, Want want, QWidget *parent)
    : QDialog(parent), m_manager(manager), m_serial(serial), m_want(want)
{
    setWindowTitle("Pick from screen");
    resize(780, 720);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(12);
    auto *phone = new PhoneChooser(m_manager, m_serial);
    connect(phone, &PhoneChooser::chosen, this, &ScreenPicker::setPhone);
    lay->addWidget(phone);
    auto *middle = new QHBoxLayout;
    middle->setSpacing(16);
    m_screen = new PhoneScreen;
    m_list = new QListWidget;
    m_list->setObjectName("elements");
    m_list->setFixedWidth(360);
    m_list->setTextElideMode(Qt::ElideRight);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    middle->addWidget(m_screen, 1);
    middle->addWidget(m_list);
    lay->addLayout(middle, 1);
    m_status = new QLabel;
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);  // it has text from web pages
    m_status->setMinimumHeight(34);
    lay->addWidget(m_status);

    auto *row = new QHBoxLayout;
    m_again = new QPushButton("READ AGAIN");
    m_again->setToolTip("After you changed something on the phone");
    m_again->setAutoDefault(false);
    connect(m_again, &QPushButton::clicked, this, &ScreenPicker::read);
    row->addWidget(m_again);
    row->addStretch();
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    m_ok = bb->button(QDialogButtonBox::Ok);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    row->addWidget(bb);
    lay->addLayout(row);

    connect(m_screen, &PhoneScreen::clicked, this, &ScreenPicker::chooseAt);
    m_screen->setDrawing(m_want == Element || m_want == Area);
    connect(m_screen, &PhoneScreen::drawn, this, [this](QRect area) {
        ++m_asked;
        const QSignalBlocker b(m_list);
        m_list->setCurrentRow(-1);
        chooseArea(area, {}, {});
    });
    connect(m_screen, &PhoneScreen::doubleClicked, this, [this] {
        if (m_ok->isEnabled())
            accept();
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, &QDialog::accept);
    connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) {
        if (!item)
            return;
        const QJsonObject e = item->data(Qt::UserRole).toJsonObject();
        const QPoint middle(e.value("x").toInt(), e.value("y").toInt());
        m_screen->setChosen(item->data(Qt::UserRole + 1).toInt(), middle);
        ++m_asked;
        m_want == Point ? choose({}, middle, true) : chooseElement(e);
    });
    read();
}

void ScreenPicker::say(const QString &text, bool problem)
{
    m_status->setStyleSheet("color: " + (problem ? Amber : Legend) + ";");
    m_status->setText(text);
}

void ScreenPicker::setPhone(const QString &serial)
{
    m_serial = serial;
    m_screen->setPicture({});
    showElements({});
    read();
}

void ScreenPicker::read()
{
    m_again->setEnabled(false);
    m_ok->setEnabled(false);
    m_text.clear();
    m_point = {};
    m_area = {};
    m_id.clear();
    const int asked = ++m_asked, reading = ++m_reading;
    if (m_serial.isEmpty())
        return say("This phone is no longer connected. Connect it again, or choose another one.", true);
    say("Reading the screen…");
    // The picture last, as it is quick: what is marked on it is as new as possible.
    m_manager->touchAsync(m_serial, "list", {{"all", "1"}}, this, [this, asked, reading](const QJsonObject &r) {
        if (reading != m_reading)
            return;
        m_manager->screenshotAsync(m_serial, this, [this, r, asked, reading](const QByteArray &png, const QString &error) {
            if (reading != m_reading)
                return;
            m_again->setEnabled(true);
            QPixmap picture;
            picture.loadFromData(png);
            m_screen->setPicture(picture);
            showElements(r.value("elements").toArray());
            if (asked != m_asked)
                return;
            if (!r.value("ok").toBool())
                return say(r.value("error").toString(), true);
            if (picture.isNull())
                return say("There is no picture, " + error + ". Choose from the list.", true);
            say(m_want == Point ? "Click the place to tap, or choose from the list."
                : m_want == Text ? "Click a text on the screen, or choose from the list."
                : m_want == Id ? "Click the element to tap, or choose from the list. The list also has what is off screen."
                : m_want == Area ? "Click an element, or drag a frame around anything. The step taps a random point in it."
                                 : "Click what to tap, or choose from the list. The list also has what is off screen.");
        });
    });
}

void ScreenPicker::showElements(const QJsonArray &elements)
{
    m_visible = {};
    const QSignalBlocker b(m_list);
    m_list->clear();
    for (const QJsonValue &v : elements) {
        const QJsonObject e = v.toObject();
        const QString name = e.value("name").toString(), state = e.value("state").toString();
        const bool visible = state == "visible";
        // Without a name or an id there is nothing to find it by, and what is off
        // screen has no coordinates to tap.
        const bool hasId = (m_want == Id || m_want == Element) && !e.value("id").toString().isEmpty();
        if (state == "hidden" || (!visible && (m_want == Point || m_want == Area || (name.isEmpty() && !hasId))) || (m_want == Text && name.isEmpty()))
            continue;
        auto *item = new QListWidgetItem(QString("%1  (%2%3)").arg(name.isEmpty() ? "no name" : name, e.value("kind").toString(),
                                                                  visible ? QString() : ", " + state), m_list);
        item->setData(Qt::UserRole, e);
        item->setData(Qt::UserRole + 1, visible ? int(m_visible.size()) : -1);
        if (visible)
            m_visible.append(e);
    }
    m_list->setCurrentRow(-1);
    m_screen->setElements(m_visible);
    m_screen->setChosen(-1, {});
}

void ScreenPicker::chooseAt(int element, QPoint point)
{
    const int asked = ++m_asked;
    {
        const QSignalBlocker b(m_list);
        m_list->setCurrentRow(-1);
        for (int i = 0; element >= 0 && m_want != Point && i < m_list->count(); ++i)
            if (m_list->item(i)->data(Qt::UserRole + 1).toInt() == element)
                m_list->setCurrentRow(i);
    }
    if (m_want == Point) {
        m_screen->setChosen(-1, point);
        return choose({}, point, false);
    }
    m_screen->setChosen(element, point);
    if (element >= 0) {
        return chooseElement(m_visible[element].toObject());
    }
    if (m_want == Area) {
        m_ok->setEnabled(false);
        m_screen->setChosen(-1, {});
        return say("There is no element here. Drag a frame around what the step should tap.", true);
    }
    if (m_want == Id) {
        m_ok->setEnabled(false);
        m_screen->setChosen(-1, {});
        return say("There is no element here. For anything else, use the step Tap an area.", true);
    }
    // Nothing that is marked, but there can be a text.
    m_ok->setEnabled(false);
    say("Looking what is there…");
    m_manager->touchAsync(m_serial, "at", {{"x", QString::number(point.x())}, {"y", QString::number(point.y())}}, this,
                          [this, asked, point](const QJsonObject &r) {
        if (asked != m_asked)
            return;
        if (!r.value("ok").toBool())
            return say(r.value("error").toString(), true);
        static const QRegularExpression rx("^[^\"]* \"(.*)\"(?: \\([^\"]*\\))?(?: id [-0-9a-f]+)?$");
        choose(rx.match(r.value("reply").toString()).captured(1), point, false);
    });
}

void ScreenPicker::chooseElement(const QJsonObject &e)
{
    const QString name = e.value("name").toString();
    if (m_want == Text || (m_want == Element && !name.isEmpty()))
        return choose(name, {e.value("x").toInt(), e.value("y").toInt()}, true);
    if (m_want == Id || (m_want == Element && !e.value("id").toString().isEmpty()))
        return chooseId(e);
    QRect biggest;  // a link over two lines has two
    for (const QJsonValue &v : e.value("areas").toArray()) {
        const QRect a(QPoint(v["left"].toInt(), v["top"].toInt()), QPoint(v["right"].toInt() - 1, v["bottom"].toInt() - 1));
        if (qint64(a.width()) * a.height() > qint64(biggest.width()) * biggest.height())
            biggest = a;
    }
    chooseArea(biggest, e.value("kind").toString(), name);
}

void ScreenPicker::chooseId(const QJsonObject &e)
{
    const QString name = e.value("name").toString();
    m_text.clear();
    m_area = {};
    m_point = {e.value("x").toInt(), e.value("y").toInt()};
    m_isElement = true;
    m_id = e.value("id").toString();
    m_label = e.value("kind").toString() + (name.isEmpty() ? QString(" without a text") : " \"" + name + '"');
    m_ok->setEnabled(!m_id.isEmpty());
    if (m_id.isEmpty())
        return say("This Chromium build has no element IDs. Install a newer one, or use another tap step.", true);
    // Such a number at the end is all that tells it from others.
    if (m_id.contains('-'))
        return say("The " + m_label + ", ID " + m_id + ". Others look the same, so the ID only has its place among them. "
                   "It can become another one when the page gets more or fewer of them.", true);
    say("The " + m_label + ", ID " + m_id + ".");
}

void ScreenPicker::chooseArea(const QRect &area, const QString &kind, const QString &name)
{
    m_text.clear();
    m_id.clear();
    m_point = area.center();
    m_area = area;
    m_kind = kind;
    m_isElement = !kind.isEmpty();
    m_ok->setEnabled(area.isValid());
    say(QString("A random point in %1, %2x%3 at %4, %5.")
            .arg(kind.isEmpty() ? QString("this frame") : "this " + kind + (name.isEmpty() ? QString() : " \"" + name + '"'))
            .arg(area.width()).arg(area.height()).arg(area.x()).arg(area.y()));
}

void ScreenPicker::choose(const QString &text, QPoint point, bool isElement)
{
    m_area = {};
    m_id.clear();
    m_kind.clear();
    m_text = text;
    if (m_text.size() > kMaxName && m_text.endsWith("..."))
        m_text.chop(3);  // Chromium finds it by a part too
    m_point = point;
    m_isElement = isElement;
    const QString place = QString("%1, %2").arg(point.x()).arg(point.y());
    if (m_want == Text && m_text.isEmpty()) {
        m_ok->setEnabled(false);
        return say("There is no text at this place. Click another one.", true);
    }
    m_ok->setEnabled(true);
    say(!m_text.isEmpty()   ? '"' + m_text + '"'
        : m_want == Element ? "This has no text, so the step will tap the place " + place + "."
                            : "The place " + place + ".");
}
