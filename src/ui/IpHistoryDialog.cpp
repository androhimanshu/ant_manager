#include "IpHistoryDialog.h"

#include "../IpHistory.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

static constexpr int kMaxRows = 5000;  // the file has them all

IpHistoryDialog::IpHistoryDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle("IP history");
    resize(720, 520);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);

    auto *top = new QHBoxLayout;
    m_phone = new QComboBox;
    m_phone->setMinimumWidth(260);
    connect(m_phone, &QComboBox::activated, this, &IpHistoryDialog::reload);
    m_count = new QLabel;
    top->addWidget(m_phone);
    top->addStretch();
    top->addWidget(m_count);
    lay->addLayout(top);

    m_table = new QTableWidget(0, 5);
    m_table->setHorizontalHeaderLabels({"Time", "Phone", "Serial number", "Public IP", "Deleted in"});
    m_table->verticalHeader()->hide();
    m_table->setShowGrid(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    lay->addWidget(m_table);

    auto *row = new QHBoxLayout;
    m_open = new QPushButton("OPEN FILE");
    m_open->setToolTip(IpHistory::path());
    connect(m_open, &QPushButton::clicked, this,
            [] { QDesktopServices::openUrl(QUrl::fromLocalFile(IpHistory::path())); });
    m_clear = new QPushButton("DELETE HISTORY");
    connect(m_clear, &QPushButton::clicked, this, &IpHistoryDialog::clearAll);
    for (QPushButton *b : {m_open, m_clear}) {
        b->setAutoDefault(false);
        row->addWidget(b);
    }
    row->addStretch();
    lay->addLayout(row);
    reload();
    auto *timer = new QTimer(this);  // for the time that is left
    connect(timer, &QTimer::timeout, this, &IpHistoryDialog::reload);
    timer->start(30'000);
}

void IpHistoryDialog::reload()
{
    const QList<IpHistory::Entry> all = IpHistory::entries();
    const QString chosen = m_phone->currentData().toString();
    {
        const QSignalBlocker b(m_phone);
        m_phone->clear();
        m_phone->addItem("All phones", QString());
        QSet<QString> seen;
        for (auto e = all.crbegin(); e != all.crend(); ++e) {  // with their latest names
            if (seen.contains(e->serial))
                continue;
            seen.insert(e->serial);
            m_phone->addItem(e->phone + "  (" + e->serial + ')', e->serial);
        }
        m_phone->setCurrentIndex(qMax(0, m_phone->findData(chosen)));
    }
    const QString serial = m_phone->currentData().toString();
    QList<IpHistory::Entry> shown;
    int total = 0;
    for (auto e = all.crbegin(); e != all.crend(); ++e) {
        if (!serial.isEmpty() && e->serial != serial)
            continue;
        ++total;
        if (shown.size() < kMaxRows)
            shown.append(*e);
    }
    m_table->setRowCount(int(shown.size()));
    for (int i = 0; i < shown.size(); ++i) {
        const IpHistory::Entry &e = shown[i];
        const qint64 minutes = qMax<qint64>(1, (e.secondsLeft() + 59) / 60);
        const QString cells[] = {e.time.toString("yyyy-MM-dd HH:mm:ss"), e.phone, e.serial, e.ip,
                                 minutes < 60 ? QString("%1 min").arg(minutes)
                                              : QString("%1 h %2 min").arg(minutes / 60).arg(minutes % 60)};
        for (int c = 0; c < 5; ++c)
            m_table->setItem(i, c, new QTableWidgetItem(cells[c]));
    }
    m_count->setText(all.isEmpty() ? QString("Nothing stored yet. Use the Store IP step in a loop.")
                     : total > shown.size() ? QString("Newest %1 of %2").arg(shown.size()).arg(total)
                     : total == 1         ? QString("1 address")
                                          : QString("%1 addresses").arg(total));
    m_open->setEnabled(!all.isEmpty());
    m_clear->setEnabled(!all.isEmpty());
}

void IpHistoryDialog::clearAll()
{
    if (QMessageBox::question(this, "Delete history", "Delete the IP history of all phones? This can't be undone.",
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    QString error;
    if (!IpHistory::clear(&error))
        QMessageBox::warning(this, "Delete history", "Could not delete the history: " + error);
    reload();
}
