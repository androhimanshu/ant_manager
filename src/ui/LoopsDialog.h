#pragma once

#include "../Device.h"
#include "../Loop.h"

#include "StepDelegate.h"

#include <QDialog>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QMap>
#include <QVariantAnimation>

class DeviceManager;
class LoopRunner;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class StepList;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTimer;
class SoundPicker;

// Creates, changes, tests and runs loops. Not modal.
class LoopsDialog : public QDialog
{
    Q_OBJECT
public:
    LoopsDialog(DeviceManager *manager, LoopRunner *runner, QWidget *parent = nullptr);
    void setDragSteps(bool on);  // whether dragging rearranges them
    void setDevices(const DeviceList &devices);
    void selectPhone(const QString &serial);

signals:
    void dragStepsChanged(bool on);

protected:
    void closeEvent(QCloseEvent *e) override;
    void reject() override;  // Escape
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    QWidget *buildLoops();
    QWidget *buildSteps();
    QWidget *buildStepForm();
    QWidget *buildRunBar();

    void reloadNames(const QString &select);
    void showLoop(const Loop &loop);
    void newLoop();
    void deleteLoop();
    void importLoops();
    void exportLoops(const QStringList &names);
    QStringList popups() const;  // in the field
    bool save();
    bool askToSave();        // false = the user wants to stay
    void setDirty(bool dirty);

    // Undo and redo. Every change of the loop goes through setDirty(true).
    struct State {
        Loop loop;
        int row = -1;
    };
    State now() const;       // with what is in the widgets
    void remember();         // the state before a change
    void goBack(QList<State> *from, QList<State> *to);
    void forgetChanges();    // another loop is shown

    void addBlock(const QString &kind);  // chosen in the BlockPicker
    void addStep(const QString &kind);
    void moveStep(int by);
    QList<int> movedWith(const QList<int> &rows) const;  // the steps that dragging these moves
    void moveSteps(const QList<int> &rows, int row, int to);  // see StepList::onMove
    void duplicateStep();
    void removeStep();
    void selectStep(int row);
    void selectSteps(const QList<int> &rows, int current);  // current: the one that can be edited
    void selectionChanged();
    void showStep();
    void fillInner(const QString &chosen);  // the loops that a step can run
    QStringList variableNames() const;      // that this loop and those that it runs set
    void labelText(const LoopStep &s);
    void readStep();         // from the form into m_loop
    void refreshStepList();

    void fillVariableMenu();
    void pick();
    bool pickFromScreen();
    void chooseTab();
    QString phoneToPick() const;
    void findIndex(const QString &text, int x, int y, int index);
    void run(const Loop &loop, const Variables::Map &variables = {}, bool test = false);
    void updateRun();
    int firstRow(const QString &serial) const;
    void showResults(const QJsonObject &status, int first);
    void message(const QString &text, bool ok);
    QString phone() const;

    DeviceManager *m_manager;
    LoopRunner *m_runner;
    Loop m_loop;
    QList<State> m_undo, m_redo;
    State m_last;            // before the next change
    QJsonObject m_saved;     // the loop as it is in its file
    int m_changed = -2;      // what the last change was about, to undo typing at once: see remember()
    const QWidget *m_changedIn = nullptr;  // only compared
    QElapsedTimer m_sinceChange;
    QString m_savedName;     // the loop's file, or empty if it is new
    bool m_dirty = false;
    bool m_loading = false;  // the widgets are being filled in, not edited
    int m_testRow = -1;      // the step that is or was tested, on m_testSerial
    QString m_testSerial;
    int m_followed = -1;     // the running row that was last scrolled to
    QMap<int, StepDelegate::State> m_prevStepState;  // previous state per row, to detect changes
    QMap<int, QVariantAnimation *> m_flashAnims;     // row -> flash pulse animation

    QListWidget *m_names;
    StepList *m_steps;
    QLabel *m_selected;  // which step can be edited
    QLineEdit *m_label, *m_name, *m_text, *m_id, *m_tabId, *m_variable, *m_popups;
    QSpinBox *m_rounds, *m_index, *m_x, *m_y, *m_width, *m_height, *m_count;
    QDoubleSpinBox *m_pause, *m_seconds;
    QCheckBox *m_forever, *m_drag;
    QComboBox *m_type, *m_check, *m_from, *m_compare, *m_tabBy, *m_direction, *m_key, *m_onFail, *m_phone, *m_inner;
    SoundPicker *m_sound;
    QFormLayout *m_form;
    QLabel *m_message, *m_state, *m_doing, *m_info, *m_empty, *m_values;
    QProgressBar *m_progress;
    QTimer *m_clock;
    QPushButton *m_save, *m_pick, *m_insert, *m_test, *m_start, *m_stop, *m_continue, *m_up, *m_down, *m_remove, *m_delete, *m_duplicate, *m_undoButton, *m_redoButton, *m_export;
};
