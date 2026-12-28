#include "ScreensDialog.h"

#include "../DeviceManager.h"
#include "LiveScreen.h"
#include "PhoneChooser.h"
#include "Theme.h"

#include <QCheckBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

#include <functional>
#include <utility>

using namespace Theme;

static constexpr int kMaxAtOnce = 12;
static constexpr int kGap = 10;
static constexpr int kTileExtra = 90;  // about the height of a tile's texts and buttons

// A label that is cut off instead of making its tile wider.
static QLabel *shortLabel(const QString &color)
{
    auto *l = new QLabel;
    l->setTextFormat(Qt::PlainText);
    l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    l->setStyleSheet("color: " + color + ";");
    return l;
}

// ---------------------------------------------------------------- one phone
class ScreenTile : public QFrame
{
public:
    ScreenTile(DeviceManager *manager, const QString &serial, const std::function<void()> &openTouch)
        : m_serial(serial), m_manager(manager)
    {
        setObjectName("card");
        auto *lay = new QVBoxLayout(this);
        lay->setContentsMargins(8, 8, 8, 8);
        lay->setSpacing(5);
        auto *top = new QHBoxLayout;
        m_name = shortLabel(Legend);
        top->addWidget(m_name, 1);
        auto *open = key("TOUCH", "Open the touch window of this phone");
        connect(open, &QPushButton::clicked, this, openTouch);
        top->addWidget(open);
        lay->addLayout(top);
        m_loop = shortLabel(LegendDim);
        lay->addWidget(m_loop);

        m_screen = new LiveScreen(manager, serial);
        m_screen->setMinimumSize(90, 160);
        connect(m_screen, &PhoneScreen::clicked, this, [this](int, QPoint p) { touch(p, p); });
        connect(m_screen, &PhoneScreen::swiped, this, &ScreenTile::touch);
        connect(m_screen, &PhoneScreen::wheeled, this, [this](QPoint p, int up) {
            if (!m_running)  // a wheel sends many
                touch(p, m_screen->wheelEnd(p, up));
        });
        connect(m_screen, &LiveScreen::speedChanged, this, [this](const QString &text) {
            if (!m_told.isValid() || m_told.elapsed() > 3000)
                say(text, LegendDim);
        });
        lay->addWidget(m_screen, 1);

        m_keys = new QWidget;
        auto *keys = new QHBoxLayout(m_keys);
        keys->setContentsMargins(0, 0, 0, 0);
        keys->setSpacing(4);
        for (const auto &[name, tip] : {std::pair{QString("back"), "Press the phone's back button"}, std::pair{QString("home"), "Show the phone's home screen"},
                                        std::pair{QString("wake"), "Turn the screen on. This doesn't unlock the phone"}}) {
            auto *b = key(name.toUpper(), tip);
            connect(b, &QPushButton::clicked, this, [this, name = name] {
                m_screen->retrySoon();
                whenFree([this, name] { input(Touch::keyCommand(name), "Pressed " + name + "."); });
            });
            keys->addWidget(b, 1);
        }
        lay->addWidget(m_keys);
        m_status = shortLabel(LegendDim);
        lay->addWidget(m_status);
    }

    QString serial() const { return m_serial; }
    LiveScreen *screen() const { return m_screen; }
    void setTouching(bool on)
    {
        m_screen->setTouching(on);
        m_keys->setVisible(on);
        if (!on)
            m_next = nullptr;
    }
    void setDevice(const Device &d, const QString &name)
    {
        set(m_name, name);
        set(m_loop, d.loop.text.isEmpty() ? QString("No loop") : d.loop.text);
        m_loop->setStyleSheet("color: " + (d.loop.failed ? Amber : d.loop.running ? Green : LegendDim) + ";");
    }

private:
    QPushButton *key(const QString &text, const QString &tip)
    {
        auto *b = new QPushButton(text);
        b->setObjectName("small");
        b->setToolTip(tip);
        b->setAutoDefault(false);
        b->setMinimumWidth(48);
        return b;
    }
    static void set(QLabel *label, const QString &text)
    {
        label->setText(text);
        label->setToolTip(text.toHtmlEscaped());  // as it can be cut off
    }
    void say(const QString &text, const QString &color)
    {
        m_status->setStyleSheet("color: " + color + ";");
        set(m_status, text);
    }
    void tell(const QString &text, bool ok)
    {
        m_told.start();
        say(text, ok ? Legend : Amber);
    }
    // Now, or once the current command is done. Only the last one is kept.
    void whenFree(const std::function<void()> &what)
    {
        if (m_running)
            m_next = what;
        else
            what();
    }
    void touch(QPoint from, QPoint to)
    {
        whenFree([this, from, to] {
            const LiveScreen::Gesture g = m_screen->gesture(from, to);
            if (!g.problem.isEmpty())
                return tell(g.problem, false);
            if (!g.shell.isEmpty())
                return input(g.shell, g.done);
            m_running = true;
            m_manager->touchAsync(m_serial, g.command, g.params, this, [this](const QJsonObject &r) {
                const bool ok = r.value("ok").toBool();
                finished(r.value(ok ? "reply" : "error").toString(), ok);
            });
        });
    }
    void input(const QString &command, const QString &done)
    {
        m_running = true;
        m_manager->inputAsync(m_serial, "Touching…", command, this,
                              [this, done](const QString &error) { finished(error.isEmpty() ? done : error, error.isEmpty()); });
    }
    void finished(const QString &text, bool ok)
    {
        m_running = false;
        tell(text, ok);
        if (m_next)
            std::exchange(m_next, nullptr)();
    }

    QString m_serial;
    DeviceManager *m_manager;
    QLabel *m_name, *m_loop, *m_status;
    LiveScreen *m_screen;
    QWidget *m_keys;
    QElapsedTimer m_told;  // how a touch went. The speed comes back later
    bool m_running = false;
    std::function<void()> m_next;
};

// --------------------------------------------------------------- the window
ScreensDialog::ScreensDialog(DeviceManager *manager, const Config::Screens &config, QWidget *parent)
    : QDialog(parent), m_manager(manager), m_config(config)
{
    m_config.atOnce = qBound(1, m_config.atOnce, kMaxAtOnce);
    setWindowTitle("Screens");
    setWindowFlags(Qt::Window);  // with a button to maximize it
    resize(1240, 780);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(12);

    auto *top = new QHBoxLayout;
    top->setSpacing(16);
    m_live = new QCheckBox("Live");
    m_live->setToolTip("Show the screens all the time. Turn it off to save the phones' batteries");
    m_live->setChecked(m_config.live);
    connect(m_live, &QCheckBox::toggled, this, [this](bool on) {
        m_config.live = on;
        if (!on)
            for (ScreenTile *t : std::as_const(m_tiles))
                t->screen()->aboutToClose();
        for (ScreenTile *t : std::as_const(m_tiles))
            t->screen()->setLive(on);
        emit changed(m_config);
    });
    top->addWidget(m_live);
    m_touch = new QCheckBox("Touch with the mouse");
    m_touch->setToolTip("Clicks and drags on a picture then tap and swipe on that phone");
    m_touch->setChecked(m_config.touch);
    connect(m_touch, &QCheckBox::toggled, this, [this](bool on) {
        m_config.touch = on;
        for (ScreenTile *t : std::as_const(m_tiles))
            t->setTouching(on);
        emit changed(m_config);
    });
    top->addWidget(m_touch);
    top->addStretch();
    m_range = new QLabel;
    m_range->setStyleSheet("color: " + LegendDim + ";");
    top->addWidget(m_range);
    const auto button = [this](const QString &text, const QString &tip) {
        auto *b = new QPushButton(text);
        b->setToolTip(tip);
        b->setAutoDefault(false);
        return b;
    };
    m_previous = button("PREVIOUS", "Show the phones before these");
    m_next = button("NEXT", "Show the phones after these");
    connect(m_previous, &QPushButton::clicked, this, [this] {
        --m_page;
        showPage();
    });
    connect(m_next, &QPushButton::clicked, this, [this] {
        ++m_page;
        showPage();
    });
    top->addWidget(m_previous);
    top->addWidget(m_next);
    lay->addLayout(top);

    auto *body = new QHBoxLayout;
    body->setSpacing(16);
    auto *side = new QVBoxLayout;
    side->setSpacing(8);
    auto *count = new QHBoxLayout;
    count->addWidget(new QLabel("Phones at once"), 1);
    m_atOnce = new QSpinBox;
    m_atOnce->setRange(1, kMaxAtOnce);
    m_atOnce->setValue(m_config.atOnce);
    m_atOnce->setToolTip("If you tick more phones than that, PREVIOUS and NEXT show the others");
    connect(m_atOnce, &QSpinBox::valueChanged, this, [this](int n) {
        // The first phone seen now stays in view.
        m_page = m_page * m_config.atOnce / n;
        m_config.atOnce = n;
        showPage();
        emit changed(m_config);
    });
    count->addWidget(m_atOnce);
    side->addLayout(count);
    m_list = new QListWidget;
    m_list->setObjectName("loops");
    m_list->setToolTip("Tick the phones to show");
    connect(m_list, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
        const QString serial = item->data(Qt::UserRole).toString();
        m_config.hidden.removeAll(serial);
        if (item->checkState() != Qt::Checked)
            m_config.hidden << serial;
        showPage();
        emit changed(m_config);
    });
    side->addWidget(m_list, 1);
    auto *ticks = new QHBoxLayout;
    auto *all = button("ALL", "Tick every phone"), *none = button("NONE", "Untick every phone");
    connect(all, &QPushButton::clicked, this, [this] { setTicked(true); });
    connect(none, &QPushButton::clicked, this, [this] { setTicked(false); });
    ticks->addWidget(all);
    ticks->addWidget(none);
    side->addLayout(ticks);
    auto *sideBox = new QWidget;
    side->setContentsMargins(0, 0, 0, 0);
    sideBox->setLayout(side);
    sideBox->setFixedWidth(210);
    body->addWidget(sideBox);

    auto *right = new QVBoxLayout;
    m_area = new QWidget;
    m_grid = new QGridLayout(m_area);
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setSpacing(kGap);
    right->addWidget(m_area, 1);
    m_empty = new QLabel;
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setStyleSheet("color: " + LegendDim + ";");
    right->addWidget(m_empty, 1);
    body->addLayout(right, 1);
    lay->addLayout(body, 1);

    connect(manager, &DeviceManager::devicesChanged, this, &ScreensDialog::setDevices);
    setDevices(manager->snapshot());
    showPage();
}

ScreensDialog::~ScreensDialog()
{
    for (ScreenTile *t : std::as_const(m_tiles))
        t->screen()->aboutToClose();
}

QPair<int, int> ScreensDialog::quality(int n)
{
    if (n <= 1)
        return {1600, 60};
    if (n == 2)
        return {1280, 60};
    if (n <= 4)
        return {1120, 30};
    return n <= 6 ? qMakePair(800, 30) : qMakePair(640, 20);
}

int ScreensDialog::columnsFor(int n, QSizeF space)
{
    int best = 1;
    double height = 0;
    for (int columns = 1; columns <= n; ++columns) {
        const int rows = (n + columns - 1) / columns;
        const double w = (space.width() - (columns - 1) * kGap) / columns - 16, h = (space.height() - (rows - 1) * kGap) / rows - kTileExtra;
        const double shown = qMin(h, w * 20 / 9);  // most phones are 9:20
        if (shown > height + 1) {
            height = shown;
            best = columns;
        }
    }
    return best;
}

void ScreensDialog::setDevices(const DeviceList &devices)
{
    QStringList before, now;
    for (const Device &d : std::as_const(m_devices))
        before << d.serial + '\n' + PhoneChooser::nameOf(d, m_devices);
    m_devices.clear();
    for (const Device &d : devices)
        if (d.online())
            m_devices << d;
    for (const Device &d : std::as_const(m_devices))
        now << d.serial + '\n' + PhoneChooser::nameOf(d, m_devices);
    if (now != before) {
        listPhones();
        showPage();
    }
    for (ScreenTile *t : std::as_const(m_tiles))
        for (const Device &d : std::as_const(m_devices))
            if (d.serial == t->serial())
                t->setDevice(d, PhoneChooser::nameOf(d, m_devices));
}

void ScreensDialog::listPhones()
{
    const QSignalBlocker b(m_list);
    m_list->clear();
    for (const Device &d : std::as_const(m_devices)) {
        auto *item = new QListWidgetItem(PhoneChooser::nameOf(d, m_devices), m_list);
        item->setData(Qt::UserRole, d.serial);
        item->setToolTip(d.serial);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsSelectable);
        item->setCheckState(m_config.hidden.contains(d.serial) ? Qt::Unchecked : Qt::Checked);
    }
}

void ScreensDialog::setTicked(bool all)
{
    for (const Device &d : std::as_const(m_devices)) {
        m_config.hidden.removeAll(d.serial);
        if (!all)
            m_config.hidden << d.serial;
    }
    listPhones();
    showPage();
    emit changed(m_config);
}

void ScreensDialog::showPage()
{
    DeviceList ticked;
    for (const Device &d : std::as_const(m_devices))
        if (!m_config.hidden.contains(d.serial))
            ticked << d;
    const int n = m_config.atOnce, pages = qMax(1, int((ticked.size() + n - 1) / n));
    m_page = qBound(0, m_page, pages - 1);
    const DeviceList now = ticked.mid(m_page * n, n);

    // Those that stay keep playing.
    QList<ScreenTile *> old = std::exchange(m_tiles, {});
    for (const Device &d : now) {
        ScreenTile *tile = nullptr;
        for (ScreenTile *t : std::as_const(old))
            if (t->serial() == d.serial)
                tile = t;
        old.removeOne(tile);
        m_tiles << tile;
    }
    for (ScreenTile *t : std::as_const(old))
        t->screen()->aboutToClose();
    qDeleteAll(old);
    const auto [longSide, perSecond] = quality(int(now.size()));
    for (int i = 0; i < now.size(); ++i) {
        ScreenTile *&t = m_tiles[i];
        const bool isNew = !t;
        if (isNew) {
            const QString serial = now[i].serial;
            t = new ScreenTile(m_manager, serial, [this, serial] { emit touchRequested(serial); });
            t->setTouching(m_config.touch);
        }
        t->setDevice(now[i], PhoneChooser::nameOf(now[i], m_devices));
        t->screen()->setQuality(longSide, perSecond);
        if (isNew)
            t->screen()->setLive(m_config.live);
    }

    m_previous->setVisible(pages > 1);
    m_next->setVisible(pages > 1);
    m_previous->setEnabled(m_page > 0);
    m_next->setEnabled(m_page < pages - 1);
    const int first = m_page * n + 1, last = first + int(now.size()) - 1;
    m_range->setText(pages == 1 ? QString("%1 phone%2").arg(now.size()).arg(now.size() == 1 ? "" : "s")
                     : first == last ? QString("Phone %1 of %2").arg(first).arg(ticked.size())
                                     : QString("Phones %1 to %2 of %3").arg(first).arg(last).arg(ticked.size()));
    m_area->setVisible(!now.isEmpty());
    m_empty->setVisible(now.isEmpty());
    m_empty->setText(m_devices.isEmpty() ? "No phones are online." : "Tick a phone on the left to see its screen.");
    m_columns = 0;
    arrange();
    QTimer::singleShot(0, this, &ScreensDialog::arrange);  // once the area has its size
}

void ScreensDialog::arrange()
{
    const int columns = columnsFor(qMax(1, int(m_tiles.size())), m_area->size());
    if (columns == m_columns)
        return;
    m_columns = columns;
    for (ScreenTile *t : std::as_const(m_tiles))
        m_grid->removeWidget(t);
    for (int i = 0; i < kMaxAtOnce; ++i) {
        m_grid->setColumnStretch(i, i < columns ? 1 : 0);
        m_grid->setRowStretch(i, i * columns < m_tiles.size() ? 1 : 0);
    }
    for (int i = 0; i < m_tiles.size(); ++i)
        m_grid->addWidget(m_tiles[i], i / columns, i % columns);
}

void ScreensDialog::resizeEvent(QResizeEvent *e)
{
    QDialog::resizeEvent(e);
    QTimer::singleShot(0, this, &ScreensDialog::arrange);
}
