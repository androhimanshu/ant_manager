#include "TouchDialog.h"

#include "../DeviceManager.h"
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

using namespace Theme;

static constexpr int kSettleMs = 1000;  // for the page to react before it is read again

TouchDialog::TouchDialog(DeviceManager *manager, const QString &serial, const QString &title, QWidget *parent)
    : QDialog(parent), m_manager(manager), m_serial(serial)
{
    setWindowTitle("Touch: " + title);
    resize(640, 620);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);

    auto button = [this](const QString &text, const QString &tip) {
        auto *b = new QPushButton(text);
        b->setToolTip(tip);
        b->setAutoDefault(false);  // Enter belongs to the text boxes
        m_controls << b;
        return b;
    };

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
}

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
    updateButtons();
}

void TouchDialog::setRunning(bool running)
{
    m_running = running;
    for (QWidget *w : m_controls)
        w->setEnabled(!running);
    updateButtons();
}

void TouchDialog::updateButtons()
{
    m_tap->setEnabled(!m_running && !m_list->selectedItems().isEmpty());
}
