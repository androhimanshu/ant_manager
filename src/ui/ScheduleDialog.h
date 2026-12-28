#pragma once

#include "../Schedule.h"

#include <QDialog>

class DeviceManager;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QTableWidget;

// One schedule: which loop, on which phones, and when.
class ScheduleEditor : public QDialog
{
    Q_OBJECT
public:
    ScheduleEditor(DeviceManager *manager, const Schedule &schedule, QWidget *parent = nullptr);
    Schedule schedule() const;

private:
    void update();

    Schedule m_schedule;
    QComboBox *m_loop;
    QRadioButton *m_at, *m_every;
    QLineEdit *m_times, *m_between;
    QSpinBox *m_minutes;
    QList<QCheckBox *> m_days;
    QCheckBox *m_all;
    QListWidget *m_phones;
    QLabel *m_status;
    QPushButton *m_save;
};

// The loops that start by themselves.
class ScheduleDialog : public QDialog
{
    Q_OBJECT
public:
    ScheduleDialog(DeviceManager *manager, QWidget *parent = nullptr);
    void reload();

private:
    int row() const;
    void edit(int row);  // -1 = a new one
    void remove();
    // Changes what is saved, and shows it.
    void store(const QList<Schedule> &list);

    DeviceManager *m_manager;
    QTableWidget *m_table;
    QPushButton *m_change, *m_delete;
};
