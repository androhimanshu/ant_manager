#include "RunLoopDialog.h"

#include "../Loop.h"
#include "Theme.h"
#include "Widgets.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

using namespace Theme;

RunLoopDialog::RunLoopDialog(const DeviceList &devices, const QString &lastLoop, QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Run a loop");
    setMinimumWidth(420);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);

    lay->addWidget(makeLegend("Loop", 10, LegendDim));
    m_loop = new QComboBox;
    m_loop->addItems(LoopStore::names());
    m_loop->setCurrentIndex(qMax(0, m_loop->findText(lastLoop)));
    lay->addWidget(m_loop);

    auto *row = new QHBoxLayout;
    m_ownRounds = new QCheckBox("Other number of rounds");
    m_rounds = new QSpinBox;
    m_rounds->setRange(1, Loop::kMaxRounds);
    m_forever = new QCheckBox("Until I stop it");
    row->addWidget(m_ownRounds);
    row->addWidget(m_rounds);
    row->addWidget(m_forever);
    row->addStretch();
    lay->addLayout(row);
    auto update = [this] {
        m_forever->setEnabled(m_ownRounds->isChecked());
        m_rounds->setEnabled(m_ownRounds->isChecked() && !m_forever->isChecked());
    };
    connect(m_ownRounds, &QCheckBox::toggled, this, update);
    connect(m_forever, &QCheckBox::toggled, this, update);
    update();
    // Shows what is saved, as a starting point.
    auto showRounds = [this] {
        Loop l;
        QString error;
        if (!LoopStore::load(m_loop->currentText(), &l, &error))
            return;
        m_forever->setChecked(l.rounds == 0);
        m_rounds->setValue(qMax(1, l.rounds));
    };
    connect(m_loop, &QComboBox::currentIndexChanged, this, showRounds);
    showRounds();

    lay->addSpacing(6);
    lay->addWidget(makeLegend("Phones", 10, LegendDim));
    m_phones = new QListWidget;
    m_phones->setObjectName("loops");
    m_phones->setMinimumHeight(140);
    for (const Device &d : devices) {
        if (!d.online())
            continue;
        const bool free = !d.loop.running;
        auto *item = new QListWidgetItem(d.title() + "  (" + d.serial + (free ? ")" : ", already runs a loop)"), m_phones);
        item->setData(Qt::UserRole, d.serial);
        item->setFlags(free ? Qt::ItemIsEnabled | Qt::ItemIsUserCheckable : Qt::NoItemFlags);
        item->setCheckState(free ? Qt::Checked : Qt::Unchecked);
    }
    connect(m_phones, &QListWidget::itemChanged, this, &RunLoopDialog::updateStart);
    lay->addWidget(m_phones);

    auto *buttons = new QHBoxLayout;
    auto *all = new QPushButton("ALL"), *none = new QPushButton("NONE");
    for (auto [b, state] : {std::pair{all, Qt::Checked}, std::pair{none, Qt::Unchecked}}) {
        b->setAutoDefault(false);
        connect(b, &QPushButton::clicked, this, [this, state] {
            for (int i = 0; i < m_phones->count(); ++i)
                if (m_phones->item(i)->flags() & Qt::ItemIsEnabled)
                    m_phones->item(i)->setCheckState(state);
        });
        buttons->addWidget(b);
    }
    buttons->addStretch();
    auto *cancel = new QPushButton("CANCEL");
    cancel->setAutoDefault(false);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    m_start = new QPushButton;
    m_start->setObjectName("start");
    m_start->setDefault(true);
    connect(m_start, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addWidget(cancel);
    buttons->addWidget(m_start);
    lay->addLayout(buttons);
    updateStart();
}

QString RunLoopDialog::loop() const { return m_loop->currentText(); }

int RunLoopDialog::rounds() const
{
    return !m_ownRounds->isChecked() ? -1 : m_forever->isChecked() ? 0 : m_rounds->value();
}

QStringList RunLoopDialog::serials() const
{
    QStringList list;
    for (int i = 0; i < m_phones->count(); ++i)
        if (m_phones->item(i)->checkState() == Qt::Checked)
            list << m_phones->item(i)->data(Qt::UserRole).toString();
    return list;
}

void RunLoopDialog::updateStart()
{
    const int n = int(serials().size());
    m_start->setText(n == 1 ? QString("START ON 1 PHONE") : QString("START ON %1 PHONES").arg(n));
    m_start->setEnabled(n > 0 && m_loop->count() > 0);
}
