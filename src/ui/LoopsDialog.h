#pragma once

#include "../Device.h"
#include "../Loop.h"

#include <QDialog>
#include <QJsonArray>

class DeviceManager;
class LoopRunner;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

// Creates, changes, tests and runs loops. Not modal.
class LoopsDialog : public QDialog
{
    Q_OBJECT
public:
    LoopsDialog(DeviceManager *manager, LoopRunner *runner, QWidget *parent = nullptr);
    void setDevices(const DeviceList &devices);
    void selectPhone(const QString &serial);

protected:
    void closeEvent(QCloseEvent *e) override;
    void reject() override;  // Escape

private:
    QWidget *buildLoops();
    QWidget *buildSteps();
    QWidget *buildStepForm();
    QWidget *buildRunBar();

    void reloadNames(const QString &select);
    void showLoop(const Loop &loop);
    void newLoop();
    void deleteLoop();
    bool save();
    bool askToSave();        // false = the user wants to stay
    void setDirty(bool dirty);

    void addStep(const QString &type);
    void moveStep(int by);
    void removeStep();
    void selectStep(int row);
    void showStep();
    void readStep();         // from the form into m_loop
    void refreshStepList();

    void pick();
    void choose(const QJsonArray &elements);
    void findIndex(const QString &text, int x, int y, int index);
    void run(const Loop &loop);
    void updateRun();
    void message(const QString &text, bool ok);
    QString phone() const;

    DeviceManager *m_manager;
    LoopRunner *m_runner;
    Loop m_loop;
    QString m_savedName;     // the loop's file, or empty if it is new
    bool m_dirty = false;
    bool m_loading = false;  // the widgets are being filled in, not edited
    bool m_picking = false;

    QListWidget *m_names, *m_steps;
    QLineEdit *m_name, *m_text;
    QSpinBox *m_rounds, *m_index, *m_x, *m_y, *m_count;
    QDoubleSpinBox *m_pause, *m_seconds;
    QCheckBox *m_forever;
    QComboBox *m_type, *m_check, *m_direction, *m_key, *m_onFail, *m_phone;
    QFormLayout *m_form;
    QLabel *m_message, *m_progress;
    QPushButton *m_save, *m_pick, *m_test, *m_start, *m_stop, *m_up, *m_down, *m_remove, *m_delete;
};
