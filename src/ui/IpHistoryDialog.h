#pragma once

#include <QDialog>

class QComboBox;
class QLabel;
class QPushButton;
class QTableWidget;

// Lists the public addresses the phones have had, newest first.
class IpHistoryDialog : public QDialog
{
    Q_OBJECT
public:
    explicit IpHistoryDialog(QWidget *parent = nullptr);
    void reload();

private:
    void clearAll();

    QComboBox *m_phone;
    QLabel *m_count;
    QTableWidget *m_table;
    QPushButton *m_open, *m_clear;
};
