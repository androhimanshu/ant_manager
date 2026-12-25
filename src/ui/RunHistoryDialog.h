#pragma once

#include "../RunHistory.h"

#include <QDialog>

class QLabel;
class QPushButton;
class QTableWidget;

// Lists the loops that ran, newest first, and shows the screen on which one failed.
class RunHistoryDialog : public QDialog
{
    Q_OBJECT
public:
    explicit RunHistoryDialog(QWidget *parent = nullptr);
    void reload();

private:
    void showRun();
    void clearAll();
    void fitPicture();
    void resizeEvent(QResizeEvent *e) override;

    QList<RunHistory::Entry> m_runs;  // as in the table
    QTableWidget *m_table;
    QLabel *m_count, *m_picture, *m_summary;
    QPixmap m_shown;
    QPushButton *m_open, *m_clear;
};
