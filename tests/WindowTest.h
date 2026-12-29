#pragma once

#include "ApiServer.h"
#include "DeviceManager.h"
#include "LoopRunner.h"
#include "Notifier.h"
#include "PageWatcher.h"
#include "ui/MainWindow.h"

#include <QObject>
#include <QPoint>

#include <functional>
#include <memory>

class BlockPicker;
class LoopsDialog;
class QListWidget;
class PhoneScreen;
class QPushButton;
class ScreenPicker;
class StepList;

// Edits and runs loops in the LOOPS window, with the mouse and keyboard.
class WindowTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanup();
    void cleanupTestCase();

    void drag_data();
    void drag();
    void dragSeveral_data();
    void dragSeveral();
    void severalSelected();
    void dragAnimates();
    void dragCancelled_data();
    void dragCancelled();
    void clicksStillSelect();
    void dragScrolls();
    void dragCanBeTurnedOff();
    void duplicate();
    void keys();
    void limit();
    void undoAndRedo();
    void undoTyping();
    void stepNames();
    void undoSettings();
    void pickElement();
    void pickId();
    void pickOtherPhone();
    void pickTab();
    void closeOpenTab();
    void tabId();
    void blockPicker();
    void fitsTheScreen();
    void ifId();
    void pickArea();
    void pickPoint();
    void pickText();
    void addByPicking();
    void popups();
    void ifCaptcha();
    void continueOnDashboard();
    void liveScreen();
    void liveVideo();
    void severalScreens();
    void mainWindowFits();
    void newSteps();
    void runHistory();
    void addEqual();
    void rerunHasNoTest();
    void marks();
    void anotherLoop();
    void renamedInOthers();

private:
    // Does this in the window that PICK FROM SCREEN opens, once it has the screen.
    void inPicker(const std::function<void(ScreenPicker *, PhoneScreen *)> &what);
    QPushButton *button(const QString &text) const;
    BlockPicker *picker() const;  // opens it
    void add(const QString &name);
    void addExample();
    QString list() const;  // the first word of each step
    QPoint at(int row, int dy = 0) const;
    void press(QPoint p);
    void click(int row, Qt::KeyboardModifiers modifiers = {});
    QList<int> selected() const;
    void move(QPoint p);
    void release(QPoint p);

    std::unique_ptr<DeviceManager> m_manager;
    std::unique_ptr<PageWatcher> m_watcher;
    std::unique_ptr<LoopRunner> m_runner;
    std::unique_ptr<ApiServer> m_server;
    std::unique_ptr<Notifier> m_notifier;
    std::unique_ptr<MainWindow> m_window;
    LoopsDialog *m_dialog = nullptr;
    QListWidget *m_names = nullptr;
    StepList *m_steps = nullptr;
};
