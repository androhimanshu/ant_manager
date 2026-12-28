#include "Fixture.h"
#include "LoopsTest.h"
#include "ManagerTest.h"
#include "NotifierTest.h"
#include "ScheduleTest.h"
#include "VariablesTest.h"
#include "WindowTest.h"

#include "Device.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QTest>

// Qt and the font system keep memory until the end, which is no error.
extern "C" const char *__asan_default_options() { return "detect_leaks=0"; }

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qRegisterMetaType<Device>();
    qRegisterMetaType<DeviceList>();
    FakePhones phones;
    QApplication app(argc, argv);
    app.setStyle("Fusion");
    Theme::loadFonts();
    QFont font(Theme::Sans);
    font.setPixelSize(13);
    app.setFont(font);

    QString error;
    if (!phones.ready(&error)) {
        qCritical("%s", qPrintable(error));
        return 1;
    }
    // ant-tests [suite] [options of Qt Test, such as the name of one test]
    QStringList args = app.arguments();
    const QString only = args.size() > 1 ? args.takeAt(1) : QString();
    VariablesTest variables;
    ManagerTest manager;
    LoopsTest loops;
    ScheduleTest schedule;
    NotifierTest notifier;
    WindowTest window;
    const std::pair<const char *, QObject *> suites[] = {
        {"variables", &variables}, {"manager", &manager}, {"loops", &loops}, {"schedule", &schedule}, {"notifier", &notifier}, {"window", &window}};
    int failed = 0;
    bool known = false;
    for (const auto &[name, suite] : suites) {
        if (!only.isEmpty() && only != name)
            continue;
        known = true;
        failed += QTest::qExec(suite, args) != 0;
    }
    if (!known)
        qCritical("There is no suite \"%s\", only variables, manager, loops, schedule, notifier and window.", qPrintable(only));
    return !known || failed;
}
