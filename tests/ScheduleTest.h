#pragma once

#include "DeviceManager.h"
#include "LoopRunner.h"

#include <QObject>

#include <memory>

// Starting loops at set times, and the SCHEDULE window.
class ScheduleTest : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase();
    void init();
    void cleanupTestCase();

    void next_data();
    void next();
    void problems_data();
    void problems();
    void storing();
    void startsOnce();
    void phones();
    void notStarted();
    void late();
    void onlyOne();
    void window();

private:
    std::unique_ptr<DeviceManager> m_manager;
    std::unique_ptr<LoopRunner> m_runner;
};
