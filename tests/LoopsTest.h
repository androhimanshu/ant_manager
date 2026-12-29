#pragma once

#include "DeviceManager.h"
#include "LoopRunner.h"
#include "PageWatcher.h"

#include <QObject>

#include <memory>

// Runs loops on simulated phones.
class LoopsTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanupTestCase();

    void openWaitsForThePage();
    void openWithoutTitle();
    void anElseRuns();
    void failing();
    void equalAndNotEqual_data();
    void equalAndNotEqual();
    void onlyTheRightStepsRun();
    void rerun();
    void rerunInRounds();
    void rerunUntil();
    void rerunCanBeStopped();
    void anotherLoop();
    void anotherLoopFails();
    void anotherLoopIsStopped();
    void loopsInLoops();
    void endlessLoopsAreRefused();
    void anotherLoopNeedsVariables();
    void switchTab_data();
    void switchTab();
    void closeTab();
    void closeOpenTab();
    void tabsWithIds();
    void nameOpenTab();
    void ifTabIsOpen();
    void switchToMissingTab();
    void openGoesBackToItsTab();
    void sounds();
    void onSeveralPhones();
    void readFromPage_data();
    void readFromPage();
    void readWaits();
    void popups();
    void popupsOfAnotherLoop();
    void captcha_data();
    void captcha();
    void captchaNobodyComes();
    void captchaWithoutStep();
    void captchaContinue();
    void addressLists();
    void stepNames();
    void openRandom();
    void captchaStopped();
    void tapArea();
    void tapElement();
    void tapById();
    void ifId();
    void screenStaysOn();
    void slowAnswer();
    void battery();
    void waitForBattery();
    void stopStep();
    void history();
    void historyIsLimited();

private:
    void setBattery(int level);
    std::unique_ptr<DeviceManager> m_manager;
    std::unique_ptr<PageWatcher> m_watcher;
    std::unique_ptr<LoopRunner> m_runner;
};
