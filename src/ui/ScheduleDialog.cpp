#include "ScheduleDialog.h"

#include "../DeviceManager.h"
#include "../Loop.h"
#include "Theme.h"
#include "Widgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

using namespace Theme;

static QString nextText(const Schedule &s)
{
    const QDateTime now = QDateTime::currentDateTime(), at = s.next(now);
    if (!at.isValid())
        return "never";
    const qint64 days = now.date().daysTo(at.date());
    return days == 0   ? "today " + at.toString("HH:mm")
           : days == 1 ? "tomorrow " + at.toString("HH:mm")
                       : QLocale(QLocale::English).toString(at, "ddd d MMM HH:mm");
}

// ------------------------------------------------------------- one of them
ScheduleEditor::ScheduleEditor(DeviceManager *manager, const Schedule &schedule, QWidget *parent)
    : QDialog(parent), m_schedule(schedule)
{
    setWindowTitle("Schedule a loop");
    setMinimumWidth(460);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);

    lay->addWidget(makeLegend("Loop", 10, LegendDim));
    m_loop = new QComboBox;
    m_loop->addItems(LoopStore::names());
    if (!schedule.loop.isEmpty() && m_loop->findText(schedule.loop) < 0)
        m_loop->addItem(schedule.loop);  // it was deleted
    m_loop->setCurrentIndex(qMax(0, m_loop->findText(schedule.loop)));
    lay->addWidget(m_loop);

    lay->addSpacing(6);
    lay->addWidget(makeLegend("When", 10, LegendDim));
    auto *at = new QHBoxLayout;
    m_at = new QRadioButton("At");
    m_times = new QLineEdit(schedule.times);
    m_times->setPlaceholderText("09:00, 18:30");
    m_times->setToolTip("One or more times, from 0:00 to 23:59");
    at->addWidget(m_at);
    at->addWidget(m_times, 1);
    lay->addLayout(at);
    auto *every = new QHBoxLayout;
    m_every = new QRadioButton("Every");
    m_minutes = new QSpinBox;
    m_minutes->setRange(1, Schedule::kMaxMinutes);
    m_minutes->setSuffix(" min");
    m_minutes->setValue(schedule.minutes);
    m_between = new QLineEdit(schedule.between);
    m_between->setPlaceholderText("all day, or 09:00-17:00");
    m_between->setToolTip("Counts from the first of these times, or from midnight. Hours past midnight work too: 22:00-06:00");
    every->addWidget(m_every);
    every->addWidget(m_minutes);
    every->addWidget(m_between, 1);
    lay->addLayout(every);
    for (QRadioButton *b : {m_at, m_every})
        b->setMinimumWidth(70);
    (schedule.repeats ? m_every : m_at)->setChecked(true);
    auto *days = new QHBoxLayout;
    for (int d = 0; d < 7; ++d) {
        auto *b = new QCheckBox(QLocale(QLocale::English).dayName(d + 1, QLocale::ShortFormat));
        b->setChecked(schedule.days & (1 << d));
        connect(b, &QCheckBox::toggled, this, &ScheduleEditor::update);
        days->addWidget(b);
        m_days << b;
    }
    lay->addLayout(days);

    lay->addSpacing(6);
    lay->addWidget(makeLegend("Phones", 10, LegendDim));
    m_all = new QCheckBox("Every phone that is connected at that time");
    m_all->setChecked(!schedule.loop.isEmpty() && schedule.serials.isEmpty());
    lay->addWidget(m_all);
    m_phones = new QListWidget;
    m_phones->setObjectName("loops");
    m_phones->setMinimumHeight(110);
    const auto add = [&](const QString &text, const QString &serial, bool checked) {
        auto *item = new QListWidgetItem(text, m_phones);
        item->setData(Qt::UserRole, serial);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        item->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
    };
    QStringList missing = schedule.serials;
    for (const Device &d : manager->snapshot()) {
        missing.removeAll(d.serial);
        add(d.title() + "  (" + d.serial + ")", d.serial, schedule.loop.isEmpty() ? d.online() : schedule.serials.contains(d.serial));
    }
    for (const QString &serial : std::as_const(missing))
        add(serial + "  (not connected now)", serial, true);
    lay->addWidget(m_phones);

    m_status = new QLabel;
    m_status->setWordWrap(true);
    m_status->setMinimumHeight(34);
    lay->addWidget(m_status);
    auto *row = new QHBoxLayout;
    row->addStretch();
    auto *cancel = new QPushButton("CANCEL");
    cancel->setAutoDefault(false);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    m_save = new QPushButton("SAVE");
    m_save->setObjectName("start");
    m_save->setDefault(true);
    connect(m_save, &QPushButton::clicked, this, &QDialog::accept);
    row->addWidget(cancel);
    row->addWidget(m_save);
    lay->addLayout(row);

    connect(m_loop, &QComboBox::currentIndexChanged, this, &ScheduleEditor::update);
    connect(m_at, &QRadioButton::toggled, this, &ScheduleEditor::update);
    connect(m_times, &QLineEdit::textChanged, this, &ScheduleEditor::update);
    connect(m_between, &QLineEdit::textChanged, this, &ScheduleEditor::update);
    connect(m_minutes, &QSpinBox::valueChanged, this, &ScheduleEditor::update);
    connect(m_all, &QCheckBox::toggled, this, &ScheduleEditor::update);
    connect(m_phones, &QListWidget::itemChanged, this, &ScheduleEditor::update);
    update();
}

Schedule ScheduleEditor::schedule() const
{
    Schedule s = m_schedule;
    s.loop = m_loop->currentText();
    s.repeats = m_every->isChecked();
    s.times = m_times->text().trimmed();
    s.minutes = m_minutes->value();
    s.between = m_between->text().trimmed();
    s.days = 0;
    for (int d = 0; d < 7; ++d)
        s.days |= m_days[d]->isChecked() ? 1 << d : 0;
    s.serials.clear();
    for (int i = 0; !m_all->isChecked() && i < m_phones->count(); ++i)
        if (m_phones->item(i)->checkState() == Qt::Checked)
            s.serials << m_phones->item(i)->data(Qt::UserRole).toString();
    return s;
}

void ScheduleEditor::update()
{
    const Schedule s = schedule();
    m_times->setEnabled(!s.repeats);
    m_minutes->setEnabled(s.repeats);
    m_between->setEnabled(s.repeats);
    m_phones->setEnabled(!m_all->isChecked());
    QString problem = s.problem();
    if (problem.isEmpty() && !m_all->isChecked() && s.serials.isEmpty())
        problem = "Choose at least one phone.";
    m_save->setEnabled(problem.isEmpty());
    m_status->setStyleSheet("color: " + (problem.isEmpty() ? Legend : Amber) + ";");
    m_status->setText(problem.isEmpty() ? s.describe() + ". Next: " + nextText(s) + "." : problem);
}

// ------------------------------------------------------------- all of them
ScheduleDialog::ScheduleDialog(DeviceManager *manager, QWidget *parent) : QDialog(parent), m_manager(manager)
{
    setWindowTitle("Schedule");
    resize(860, 440);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);
    m_table = new QTableWidget(0, 5);
    m_table->setHorizontalHeaderLabels({"On", "Loop", "Phones", "When", "Next"});
    m_table->verticalHeader()->hide();
    m_table->setShowGrid(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    connect(m_table, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        QList<Schedule> list = ScheduleStore::load();
        if (item->column() != 0 || item->row() >= list.size())
            return;
        list[item->row()].on = item->checkState() == Qt::Checked;
        store(list);
    });
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int r, int column) {
        if (column > 0)
            edit(r);
    });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this] {
        m_change->setEnabled(row() >= 0);
        m_delete->setEnabled(row() >= 0);
    });
    lay->addWidget(m_table, 1);
    auto *note = new QLabel("Loops only start while Ant Manager is open. The phones must be connected and unlocked, with the screen on.");
    note->setWordWrap(true);
    note->setStyleSheet("color: " + LegendDim + ";");
    lay->addWidget(note);

    auto *buttons = new QHBoxLayout;
    auto *add = new QPushButton("ADD");
    add->setObjectName("add");
    connect(add, &QPushButton::clicked, this, [this] { edit(-1); });
    m_change = new QPushButton("CHANGE");
    connect(m_change, &QPushButton::clicked, this, [this] { edit(row()); });
    m_delete = new QPushButton("DELETE");
    connect(m_delete, &QPushButton::clicked, this, &ScheduleDialog::remove);
    for (QPushButton *b : {add, m_change, m_delete}) {
        b->setAutoDefault(false);
        buttons->addWidget(b);
    }
    buttons->addStretch();
    lay->addLayout(buttons);

    auto *timer = new QTimer(this);  // the next times go by, and a loop can get another name
    connect(timer, &QTimer::timeout, this, &ScheduleDialog::reload);
    timer->start(5000);
    reload();
}

int ScheduleDialog::row() const
{
    const auto rows = m_table->selectionModel()->selectedRows();
    return rows.isEmpty() ? -1 : rows.first().row();
}

void ScheduleDialog::reload()
{
    const int chosen = row();
    const QList<Schedule> list = ScheduleStore::load();
    const QStringList loops = LoopStore::names();
    {
        const QSignalBlocker b(m_table);
        m_table->setRowCount(int(list.size()));
        for (int i = 0; i < list.size(); ++i) {
            const Schedule &s = list[i];
            QStringList phones;
            for (const QString &serial : s.serials) {
                const auto d = m_manager->get(serial);
                phones << (d ? d->title() : serial);
            }
            const bool missing = !loops.contains(s.loop);
            const QString cells[] = {{}, s.loop + (missing ? " (deleted)" : ""), phones.isEmpty() ? QString("All connected") : phones.join(", "),
                                     s.describe(), s.on ? nextText(s) : QString("off")};
            for (int c = 0; c < 5; ++c) {
                auto *item = new QTableWidgetItem(cells[c]);
                item->setToolTip(cells[c].toHtmlEscaped());
                if (c == 0) {
                    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
                    item->setCheckState(s.on ? Qt::Checked : Qt::Unchecked);
                }
                if (missing && c == 1)
                    item->setForeground(QColor(Amber));
                else if (!s.on)
                    item->setForeground(QColor(LegendDim));
                m_table->setItem(i, c, item);
            }
        }
    }
    if (chosen >= 0 && chosen < list.size())
        m_table->selectRow(chosen);
    m_change->setEnabled(row() >= 0);
    m_delete->setEnabled(row() >= 0);
}

void ScheduleDialog::store(const QList<Schedule> &list)
{
    QString error;
    if (!ScheduleStore::save(list, &error))
        QMessageBox::warning(this, "Schedule", "Could not save the schedule: " + error);
    // Not while the table is still telling about the change.
    QTimer::singleShot(0, this, &ScheduleDialog::reload);
}

void ScheduleDialog::edit(int row)
{
    if (LoopStore::names().isEmpty()) {
        QMessageBox::information(this, "Schedule", "Make a loop first, with LOOPS in the main window.");
        return;
    }
    QList<Schedule> list = ScheduleStore::load();
    if (row >= list.size())
        return;
    ScheduleEditor dlg(m_manager, row < 0 ? Schedule() : list[row], this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    if (row < 0)
        list << dlg.schedule();
    else
        list[row] = dlg.schedule();
    store(list);
}

void ScheduleDialog::remove()
{
    QList<Schedule> list = ScheduleStore::load();
    const int i = row();
    if (i < 0 || i >= list.size()
        || QMessageBox::question(this, "Delete", QString("No longer start \"%1\" by itself (%2)? The loop itself stays.").arg(list[i].loop, list[i].describe()))
               != QMessageBox::Yes)
        return;
    list.removeAt(i);
    store(list);
}
