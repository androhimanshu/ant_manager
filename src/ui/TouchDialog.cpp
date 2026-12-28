#include "TouchDialog.h"

#include "../DeviceManager.h"
#include "../ScreenVideo.h"
#include "ScreenPicker.h"
#include "Theme.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <utility>

using namespace Theme;

static constexpr int kPictureMs = 10;     // from one picture to asking for the next
static constexpr int kNoPictureMs = 2000;  // after it failed
static constexpr int kRetryVideoMs = 3000, kMaxRetryVideoMs = 60000;
static constexpr int kSettleMs = 1000;  // for the page to react before it is read again

TouchDialog::TouchDialog(DeviceManager *manager, const QString &serial, const QString &title, QWidget *parent)
    : QDialog(parent), m_manager(manager), m_serial(serial)
{
    setWindowTitle("Touch: " + title);
    resize(1040, 760);
    auto *both = new QHBoxLayout(this);
    both->setContentsMargins(16, 16, 16, 16);
    both->setSpacing(16);
    auto *left = new QVBoxLayout;
    left->setSpacing(10);
    both->addLayout(left, 1);
    auto *lay = new QVBoxLayout;
    both->addLayout(lay, 1);
    lay->setSpacing(10);

    auto button = [this](const QString &text, const QString &tip) {
        auto *b = new QPushButton(text);
        b->setToolTip(tip);
        b->setAutoDefault(false);  // Enter belongs to the text boxes
        m_controls << b;
        return b;
    };

    // the phone's screen
    m_screen = new PhoneScreen;
    m_screen->setTouching(true);
    m_screen->setSwiping(true);
    connect(m_screen, &PhoneScreen::clicked, this, [this](int element, QPoint p) {
        if (element >= 0)
            for (int i = 0; i < m_list->topLevelItemCount(); ++i)
                if (m_list->topLevelItem(i)->data(0, Qt::UserRole + 1).toInt() == element)
                    m_list->setCurrentItem(m_list->topLevelItem(i));
        whenFree([this, p] { touchScreen(p, p); });
    });
    connect(m_screen, &PhoneScreen::swiped, this, [this](QPoint from, QPoint to) { whenFree([this, from, to] { touchScreen(from, to); }); });
    connect(m_screen, &PhoneScreen::wheeled, this, [this](QPoint p, int up) {
        if (m_running)
            return;  // a wheel sends many
        // As if a finger moved the page.
        const int height = m_screen->screenSize().height(), way = up > 0 ? height / 4 : -height / 4;
        touchScreen(p, {p.x(), qBound(1, p.y() + way, height - 2)});
    });
    left->addWidget(m_screen, 1);
    auto *keys = new QHBoxLayout;
    for (const auto &[key, tip] : {std::pair{QString("back"), "Press the phone's back button"}, std::pair{QString("home"), "Show the phone's home screen"},
                                   std::pair{QString("wake"), "Turn the screen on. This doesn't unlock the phone"}}) {
        auto *b = new QPushButton(key.toUpper());
        b->setToolTip(tip);
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, this, [this, key = key] {
            m_retryMs = qMin(m_retryMs, 1000);  // WAKE is what video can have been waiting for
            whenFree([this, key] { input(Touch::keyCommand(key), "Pressed " + key + "."); });
        });
        keys->addWidget(b);
        m_keys << b;
    }
    keys->addStretch();
    m_marks = new QCheckBox("Mark elements");
    m_marks->setToolTip("Frame what can be tapped, as it was when the list was last read");
    connect(m_marks, &QCheckBox::toggled, this, &TouchDialog::markElements);
    keys->addWidget(m_marks);
    left->addLayout(keys);
    auto *speed = new QHBoxLayout;
    m_live = new QCheckBox("Live");
    m_live->setToolTip("Show the phone's screen all the time. Turn it off to save its battery");
    m_live->setChecked(true);
    m_rate = new QLabel;
    m_rate->setTextFormat(Qt::PlainText);
    m_rate->setStyleSheet("color: " + LegendDim + ";");
    m_touching = new QCheckBox("Touch with the mouse");
    m_touching->setToolTip("Turn it off to only watch, so that clicks on the picture do nothing");
    m_touching->setChecked(true);
    connect(m_touching, &QCheckBox::toggled, this, [this](bool on) {
        m_screen->setTouching(on);
        for (QWidget *b : std::as_const(m_keys))
            b->setEnabled(on);
        if (!on)
            m_next = nullptr;
        emit touchingChanged(on);
    });
    speed->addWidget(m_live);
    speed->addWidget(m_touching);
    speed->addWidget(m_rate, 1);
    left->addLayout(speed);
    m_pictureTimer = new QTimer(this);
    m_pictureTimer->setSingleShot(true);
    connect(m_pictureTimer, &QTimer::timeout, this, &TouchDialog::nextPicture);
    connect(m_live, &QCheckBox::toggled, this, &TouchDialog::showLive);
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        showLive();  // the window can have been minimized
        showSpeed();
    });
    timer->start(1000);

    auto *top = new QHBoxLayout;
    auto *readButton = button("READ SCREEN", "List what can be tapped in Chromium");
    connect(readButton, &QPushButton::clicked, this, &TouchDialog::read);
    top->addWidget(readButton);
    m_all = new QCheckBox("Include what is off screen");
    connect(m_all, &QCheckBox::toggled, this, &TouchDialog::read);
    m_controls << m_all;
    top->addWidget(m_all);
    top->addStretch();
    for (const QString direction : {"up", "down"}) {
        auto *b = button("SWIPE " + direction.toUpper(),
                         direction == "up" ? "Move further down the page" : "Move further up the page");
        connect(b, &QPushButton::clicked, this, [this, direction] { send("swipe", {{"direction", direction}}); });
        top->addWidget(b);
    }
    lay->addLayout(top);

    m_list = new QTreeWidget;
    m_list->setObjectName("elements");
    m_list->setHeaderLabels({"Name", "Kind", "State", "Position"});
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int c : {1, 2, 3})
        m_list->header()->setSectionResizeMode(c, QHeaderView::ResizeToContents);
    connect(m_list, &QTreeWidget::itemSelectionChanged, this, &TouchDialog::updateButtons);
    connect(m_list, &QTreeWidget::itemDoubleClicked, this, &TouchDialog::tapSelected);
    lay->addWidget(m_list, 1);

    m_tap = button("TAP SELECTED", "Tap the selected row. Double-clicking it does the same");
    connect(m_tap, &QPushButton::clicked, this, &TouchDialog::tapSelected);
    lay->addWidget(m_tap);

    auto textRow = [&](QLineEdit *&edit, const QString &hint, const QString &label, const QString &tip,
                       const QString &command) {
        auto *row = new QHBoxLayout;
        edit = new QLineEdit;
        edit->setPlaceholderText(hint);
        edit->setMaxLength(500);
        m_controls << edit;
        auto *b = button(label, tip);
        b->setMinimumWidth(90);
        auto go = [this, e = edit, command] {
            if (!m_running && !e->text().isEmpty())
                send(command, {{"text", e->text()}});
        };
        connect(edit, &QLineEdit::returnPressed, this, go);
        connect(b, &QPushButton::clicked, this, go);
        row->addWidget(edit, 1);
        row->addWidget(b);
        lay->addLayout(row);
    };
    textRow(m_tapText, "Text of a button or link, on or off screen", "TAP TEXT",
            "Scroll to the element with this text and tap it", "tap");
    textRow(m_typeText, "Text to type. Tap a text box first", "TYPE",
            "Type into the text box that has the focus on the phone", "type");

    m_status = new QLabel;
    m_status->setWordWrap(true);
    m_status->setTextFormat(Qt::PlainText);  // contains text from web pages
    m_status->setMinimumHeight(34);
    lay->addWidget(m_status);

    read();
    showLive();
}

TouchDialog::~TouchDialog()
{
    delete m_video;
}

void TouchDialog::setTouching(bool on)
{
    m_touching->setChecked(on);
}

// ---------------------------------------------------------- the phone's screen
void TouchDialog::showLive()
{
    if (!m_live->isChecked() || isMinimized()) {
        delete std::exchange(m_video, nullptr);
        m_plays = false;
        m_pictureTimer->stop();
        m_sinceSpeed.invalidate();
        m_rate->setText("Paused");
        return;
    }
    if (m_rate->text() == "Paused")
        m_rate->clear();
    const bool canPlay = ScreenVideo::isAvailable();
    if (canPlay && !m_video && (m_retryMs == 0 || m_sinceVideo.elapsed() > m_retryMs))
        startVideo();
    if ((!canPlay || m_retryMs > 0) && !m_plays && !m_pictureTimer->isActive())
        nextPicture();
}

void TouchDialog::startVideo()
{
    m_video = new ScreenVideo(m_serial);
    connect(m_video, &ScreenVideo::pictureReady, this, [this] {
        QSize screen;
        const QImage picture = m_video ? m_video->take(&screen) : QImage();
        if (picture.isNull())
            return;
        m_plays = true;
        m_retryMs = 0;
        m_pictureTimer->stop();
        ++m_pictures;
        m_screen->setPicture(QPixmap::fromImage(picture), screen);
    });
    connect(m_video, &ScreenVideo::ended, this, [this](const QString &) {
        if (sender() != m_video)
            return;
        delete std::exchange(m_video, nullptr);
        m_plays = false;
        m_retryMs = qBound(kRetryVideoMs, 2 * m_retryMs, kMaxRetryVideoMs);
        m_sinceVideo.start();
        showLive();
    });
    m_video->start();
}

void TouchDialog::showSpeed()
{
    const bool plays = m_video && (m_plays || m_retryMs == 0);
    if (m_sinceSpeed.isValid() && (m_pictures > 0 || plays)) {
        const double n = m_pictures * 1000.0 / qMax<qint64>(1, m_sinceSpeed.elapsed());
        // A video only has new pictures while something moves.
        m_rate->setText(plays ? (m_screen->screenSize().isEmpty() ? QString("Starting…") : QString("Video, %1 pictures a second").arg(qRound(n)))
                                : QString("%1 pictures a second").arg(n, 0, 'f', 1));
    }
    m_pictures = 0;
    m_sinceSpeed.start();
}

void TouchDialog::nextPicture()
{
    if (m_fetching || m_plays || !m_live->isChecked() || isMinimized())
        return;
    m_fetching = true;
    m_manager->pictureAsync(m_serial, this, [this](const QImage &picture, const QString &error) {
        m_fetching = false;
        if (!m_live->isChecked() || m_plays)
            return;
        if (picture.isNull()) {
            m_rate->setText("No picture: " + error);
            m_pictureTimer->start(kNoPictureMs);
            return;
        }
        ++m_pictures;
        m_screen->setPicture(QPixmap::fromImage(picture));
        m_pictureTimer->start(kPictureMs);
    });
}

bool TouchDialog::isChromium() const
{
    const auto d = m_manager->get(m_serial);
    return d && d->page.known && d->page.foreground;
}

void TouchDialog::whenFree(const std::function<void()> &what)
{
    if (m_running)
        m_next = what;
    else
        what();
}

void TouchDialog::touchScreen(QPoint from, QPoint to)
{
    if (!isChromium())
        return input(Touch::pointerCommand(from, to), from == to ? QString("Tapped at %1, %2.").arg(from.x()).arg(from.y()) : QString("Swiped."));
    if (from == to)
        return send("tap", {{"x", QString::number(from.x())}, {"y", QString::number(from.y())}});
    const QPoint way = to - from;
    if (qAbs(way.x()) > qAbs(way.y())) {
        m_status->setStyleSheet("color: " + Amber + ";");
        m_status->setText("In Chromium, swipes only go up and down.");
        return;
    }
    send("swipe", {{"direction", way.y() < 0 ? "up" : "down"}});
}

void TouchDialog::input(const QString &shellCommand, const QString &done)
{
    setRunning(true);
    m_manager->inputAsync(m_serial, "Touching…", shellCommand, this, [this, done](const QString &error) {
        m_status->setStyleSheet("color: " + (error.isEmpty() ? Legend : Amber) + ";");
        m_status->setText(error.isEmpty() ? done : error);
        setRunning(false);
    });
}

void TouchDialog::markElements()
{
    QJsonArray visible;
    for (int i = 0; m_marks->isChecked() && i < m_list->topLevelItemCount(); ++i) {
        const QJsonObject e = m_list->topLevelItem(i)->data(0, Qt::UserRole).toJsonObject();
        const bool shown = e.value("state").toString() == "visible";
        m_list->topLevelItem(i)->setData(0, Qt::UserRole + 1, shown ? int(visible.size()) : -1);
        if (shown)
            visible.append(e);
    }
    m_screen->setElements(visible);
}

// ---------------------------------------------------------------- the list

void TouchDialog::send(const QString &command, const Touch::Params &params)
{
    if (m_running)
        return;
    setRunning(true);
    m_status->setStyleSheet("color: " + LegendDim + ";");
    m_status->setText(command == "list" ? "Reading the screen…" : "Running…");
    m_manager->touchAsync(m_serial, command, params, this,
                          [this, command](const QJsonObject &r) { onResult(command, r); });
}

void TouchDialog::read()
{
    send("list", {{"all", m_all->isChecked() ? "1" : "0"}});
}

void TouchDialog::tapSelected()
{
    const auto selected = m_list->selectedItems();
    if (m_running || selected.isEmpty())
        return;
    const QJsonObject e = selected.first()->data(0, Qt::UserRole).toJsonObject();
    QString name = e.value("name").toString();

    // By name, Chromium finds the element again even if the page has moved,
    // scrolls to it, and varies the point. That needs a name that fits only
    // one row, and is not cut off.
    int matches = 0;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i)
        matches += m_list->topLevelItem(i)->text(0).compare(name, Qt::CaseInsensitive) == 0;
    if (!name.isEmpty() && matches == 1 && name.size() < 80)
        return send("tap", {{"text", name}});
    if (e.value("state").toString() == "visible")
        return send("tap", {{"x", QString::number(e.value("x").toInt())},
                            {"y", QString::number(e.value("y").toInt())}});
    m_status->setStyleSheet("color: " + Amber + ";");
    m_status->setText("Its name does not identify it. Swipe until it is on screen, then tap it.");
}

void TouchDialog::onResult(const QString &command, const QJsonObject &r)
{
    setRunning(false);
    const bool ok = r.value("ok").toBool();
    m_status->setStyleSheet("color: " + (ok ? Legend : Amber) + ";");
    if (command == "list") {
        const QJsonArray elements = r.value("elements").toArray();
        showElements(elements);
        m_status->setText(ok ? QString("%1 element%2.").arg(elements.size()).arg(elements.size() == 1 ? "" : "s")
                             : r.value("error").toString());
        return;
    }
    m_status->setText(ok ? r.value("reply").toString() : r.value("error").toString());
    if (!ok)
        return;
    if (command == "type")
        m_typeText->clear();
    // Show the new state of the screen, unless another command came first.
    QTimer::singleShot(kSettleMs, this, [this, status = m_status->text()] {
        if (!m_running && isVisible() && m_status->text() == status)
            read();
    });
}

void TouchDialog::showElements(const QJsonArray &elements)
{
    m_list->clear();
    for (const auto &value : elements) {
        const QJsonObject e = value.toObject();
        const QString name = e.value("name").toString();
        QString state = e.value("state").toString();
        if (e.value("disabled").toBool())
            state += ", disabled";
        if (e.value("selected").toBool())
            state += ", selected";
        auto *item = new QTreeWidgetItem(m_list, {name.isEmpty() ? "(no name)" : name, e.value("kind").toString(),
                                                  state,
                                                  QString("%1, %2").arg(e.value("x").toInt()).arg(e.value("y").toInt())});
        item->setData(0, Qt::UserRole, e);
        item->setToolTip(0, e.value("line").toString().toHtmlEscaped());
    }
    markElements();
    updateButtons();
}

void TouchDialog::setRunning(bool running)
{
    m_running = running;
    for (QWidget *w : m_controls)
        w->setEnabled(!running);
    updateButtons();
    // Once whoever called this is done.
    if (!running && m_next)
        QTimer::singleShot(0, this, [this] {
            if (!m_running && m_next)
                std::exchange(m_next, nullptr)();
        });
}

void TouchDialog::updateButtons()
{
    m_tap->setEnabled(!m_running && !m_list->selectedItems().isEmpty());
}
