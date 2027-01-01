#include "RunHistoryDialog.h"

#include "Theme.h"

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QUrl>
#include <QVBoxLayout>

RunHistoryDialog::RunHistoryDialog(QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Run history");
    resize(980, 620);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(10);
    auto *middle = new QHBoxLayout;
    middle->setSpacing(16);

    m_table = new QTableWidget(0, 6);
    m_table->setHorizontalHeaderLabels({"Started", "Loop", "Phone", "Rounds", "Took", "Result"});
    m_table->verticalHeader()->hide();
    m_table->setShowGrid(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    connect(m_table, &QTableWidget::currentCellChanged, this, [this](int row, int, int before, int) {
        if (row != before)
            showRun();
    });
    middle->addWidget(m_table, 1);

    auto *side = new QVBoxLayout;
    m_summary = new QLabel;
    m_summary->setWordWrap(true);
    m_summary->setTextFormat(Qt::PlainText);  // it can have text from web pages
    m_summary->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_summary->setFixedWidth(260);
    m_picture = new QLabel;
    m_picture->setAlignment(Qt::AlignCenter);
    m_picture->setWordWrap(true);
    m_picture->setStyleSheet("color: " + Theme::LegendDim + ";");
    m_picture->setFixedWidth(260);
    m_picture->setMinimumHeight(200);
    m_picture->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored);
    side->addWidget(m_summary);
    side->addWidget(m_picture, 1);
    middle->addLayout(side);
    lay->addLayout(middle, 1);

    auto *row = new QHBoxLayout;
    m_open = new QPushButton("OPEN PICTURE");
    m_open->setToolTip("Show the screen in full size");
    connect(m_open, &QPushButton::clicked, this, [this] {
        const int i = m_table->currentRow();
        if (i >= 0 && i < m_runs.size())
            QDesktopServices::openUrl(QUrl::fromLocalFile(RunHistory::picturePath(m_runs[i].id)));
    });
    m_clear = new QPushButton("DELETE HISTORY");
    connect(m_clear, &QPushButton::clicked, this, &RunHistoryDialog::clearAll);
    for (QPushButton *b : {m_open, m_clear}) {
        b->setAutoDefault(false);
        row->addWidget(b);
    }
    row->addStretch();
    m_count = new QLabel;
    row->addWidget(m_count);
    lay->addLayout(row);
    reload();
}

static QString took(const RunHistory::Entry &e)
{
    const qint64 s = qMax<qint64>(0, e.started.secsTo(e.ended));
    if (s < 60)
        return QString("%1 s").arg(s);
    if (s < 3600)
        return QString("%1 min %2 s").arg(s / 60).arg(s % 60);
    return QString("%1 h %2 min").arg(s / 3600).arg(s / 60 % 60);
}

void RunHistoryDialog::reload()
{
    const int before = m_table->currentRow();
    const QString chosen = before >= 0 && before < m_runs.size() ? m_runs[before].id : QString();
    m_runs = RunHistory::entries();
    std::reverse(m_runs.begin(), m_runs.end());
    int failed = 0, select = m_runs.isEmpty() ? -1 : 0;
    {
        const QSignalBlocker b(m_table);
        m_table->setRowCount(int(m_runs.size()));
        for (int i = 0; i < m_runs.size(); ++i) {
            const RunHistory::Entry &e = m_runs[i];
            failed += e.result == "failed";
            if (e.id == chosen)
                select = i;
            // Rounds: "3/5" or, when it ran until stopped, just "4".
            QString rounds;
            if (e.rounds > 0)
                rounds = QString("%1/%2").arg(e.round).arg(e.rounds);
            else
                rounds = QString::number(e.round);
            const QString cells[] = {e.started.toString("yyyy-MM-dd HH:mm:ss"), e.loop, e.phone, rounds,
                                     took(e), e.result};
            for (int c = 0; c < 6; ++c) {
                auto *item = new QTableWidgetItem(cells[c]);
                if (c == 5 && e.result != "stopped")
                    item->setForeground(QColor(e.result == "failed" ? Theme::Amber : Theme::Green));
                m_table->setItem(i, c, item);
            }
        }
        m_table->setCurrentCell(select, 0);
    }
    m_count->setText(m_runs.isEmpty() ? QString("No loop has run yet.")
                                      : QString("%1 run%2, %3 failed. The newest %4 are kept.")
                                            .arg(m_runs.size()).arg(m_runs.size() == 1 ? "" : "s").arg(failed).arg(RunHistory::kKeep));
    m_clear->setEnabled(!m_runs.isEmpty());
    showRun();
}

void RunHistoryDialog::showRun()
{
    const int i = m_table->currentRow();
    const bool any = i >= 0 && i < m_runs.size();
    m_shown = any && m_runs[i].picture ? QPixmap(RunHistory::picturePath(m_runs[i].id)) : QPixmap();
    m_open->setEnabled(!m_shown.isNull());
    m_summary->setText(any ? m_runs[i].summary : QString());
    if (m_shown.isNull())
        m_picture->setText(any && m_runs[i].result == "failed" ? "There is no picture of this run." : QString());
    fitPicture();
}

void RunHistoryDialog::fitPicture()
{
    if (m_shown.isNull())
        return;
    const qreal ratio = devicePixelRatioF();
    QPixmap p = m_shown.scaled(m_picture->size() * ratio, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    p.setDevicePixelRatio(ratio);
    m_picture->setPixmap(p);
}

void RunHistoryDialog::resizeEvent(QResizeEvent *e)
{
    QDialog::resizeEvent(e);
    layout()->activate();
    fitPicture();
}

void RunHistoryDialog::clearAll()
{
    if (QMessageBox::question(this, "Delete history", "Delete the history of all loops, with its pictures? This can't be undone.",
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    QString error;
    if (!RunHistory::clear(&error))
        QMessageBox::warning(this, "Delete history", "Could not delete the history: " + error);
    reload();
}
