#include "ScheduleTest.h"

#include "Fixture.h"
#include "Schedule.h"
#include "Scheduler.h"
#include "ui/ScheduleDialog.h"
#include "ui/Theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalSpy>
#include <QTableWidget>
#include <QTest>
#include <QTimer>

static Schedule at(const QString &times, int days = Schedule::kEveryDay)
{
    Schedule s;
    s.loop = "Swiper";
    s.times = times;
    s.days = days;
    return s;
}

static Schedule every(int minutes, const QString &between = {}, int days = Schedule::kEveryDay)
{
    Schedule s = at("");
    s.repeats = true;
    s.minutes = minutes;
    s.between = between;
    s.days = days;
    return s;
}

static QDateTime time(const QString &text) { return QDateTime::fromString(text, "yyyy-MM-dd HH:mm:ss"); }

static void store(const QList<Schedule> &list)
{
    QString error;
    QVERIFY2(ScheduleStore::save(list, &error), qPrintable(error));
}

void ScheduleTest::initTestCase()
{
    m_manager.reset(new DeviceManager);
    m_runner.reset(new LoopRunner(m_manager.get()));
    m_manager->refresh();
    QCOMPARE(m_manager->snapshot().size(), 4);
    QString error;
    QVERIFY(LoopStore::save(loopOf({step("swipe")}, 1, "Swiper"), &error));
}

void ScheduleTest::init()
{
    FakePhones::clear();
    QFile::remove(ScheduleStore::path());
}

void ScheduleTest::cleanupTestCase()
{
    QFile::remove(ScheduleStore::path());
    LoopStore::remove("Swiper");
    m_runner.reset();
    m_manager.reset();
}

// 2026-12-28 is a Monday.
void ScheduleTest::next_data()
{
    QTest::addColumn<Schedule>("schedule");
    QTest::addColumn<QString>("after");
    QTest::addColumn<QString>("expected");
    QTest::newRow("later today") << at("09:00") << "2026-12-28 08:59:59" << "2026-12-28 09:00:00";
    QTest::newRow("not the same moment") << at("09:00") << "2026-12-28 09:00:00" << "2026-12-29 09:00:00";
    QTest::newRow("several, unsorted") << at("18:30, 9:00") << "2026-12-28 10:00:00" << "2026-12-28 18:30:00";
    QTest::newRow("another year") << at("00:00") << "2026-12-31 23:59:59" << "2027-01-01 00:00:00";
    QTest::newRow("only Mondays") << at("09:00", 1) << "2026-12-28 09:00:00" << "2027-01-04 09:00:00";
    QTest::newRow("weekend") << at("09:00", 0x60) << "2026-12-28 09:00:00" << "2027-01-02 09:00:00";
    QTest::newRow("every 30 min") << every(30) << "2026-12-28 10:01:00" << "2026-12-28 10:30:00";
    QTest::newRow("past midnight") << every(30) << "2026-12-28 23:45:00" << "2026-12-29 00:00:00";
    QTest::newRow("from the start of the hours") << every(45, "09:10-17:00") << "2026-12-28 09:10:00" << "2026-12-28 09:55:00";
    QTest::newRow("the end is not included") << every(60, "09:00-17:00") << "2026-12-28 16:00:00" << "2026-12-29 09:00:00";
    QTest::newRow("at night") << every(60, "22:00-02:00") << "2026-12-28 23:30:00" << "2026-12-29 00:00:00";
    QTest::newRow("after the night") << every(60, "22:00-02:00") << "2026-12-28 01:00:00" << "2026-12-28 22:00:00";
    QTest::newRow("no time") << at("") << "2026-12-28 01:00:00" << "";
}

void ScheduleTest::next()
{
    QFETCH(Schedule, schedule);
    QFETCH(QString, after);
    QFETCH(QString, expected);
    QCOMPARE(schedule.next(time(after)), time(expected));
}

void ScheduleTest::problems_data()
{
    QTest::addColumn<Schedule>("schedule");
    QTest::addColumn<bool>("valid");
    QTest::newRow("time") << at("9:00") << true;
    QTest::newRow("times") << at("9:00 10:00,11:00") << true;
    QTest::newRow("not a time") << at("9:00, 25:00") << false;
    QTest::newRow("a word") << at("noon") << false;
    QTest::newRow("no day") << at("9:00", 0) << false;
    QTest::newRow("all day") << every(1) << true;
    QTest::newRow("too often") << every(0) << false;
    QTest::newRow("hours") << every(5, "9:00-10:00") << true;
    QTest::newRow("same hours") << every(5, "9:00-9:00") << false;
    QTest::newRow("half") << every(5, "9:00") << false;
}

void ScheduleTest::problems()
{
    QFETCH(Schedule, schedule);
    QFETCH(bool, valid);
    QCOMPARE(schedule.problem().isEmpty(), valid);
    QCOMPARE(schedule.next(QDateTime::currentDateTime()).isValid(), valid);
}

void ScheduleTest::storing()
{
    Schedule a = every(20, "09:00-17:00", 0x1f);
    a.serials = QStringList{"FAKE1", "FAKE2"};
    a.on = false;
    store({a, at("07:15")});
    const QList<Schedule> list = ScheduleStore::load();
    QCOMPARE(list.size(), 2);
    QVERIFY(!list[0].on && list[0].repeats && list[1].on && !list[1].repeats);
    QCOMPARE(list[0].serials, a.serials);
    QCOMPARE(list[0].describe(), QString("Mon-Fri, every 20 min, 09:00-17:00"));
    QCOMPARE(list[1].describe(), QString("Every day at 07:15"));
    ScheduleStore::renameLoop("Swiper", "Other");
    QCOMPARE(ScheduleStore::uses("Other"), 2);
    QCOMPARE(ScheduleStore::uses("Swiper"), 0);
}

void ScheduleTest::startsOnce()
{
    Schedule s = at("09:00"), off = at("09:00");
    s.serials = QStringList{"FAKE1"};
    off.serials = QStringList{"FAKE2"};
    off.on = false;
    store({s, off});
    Scheduler scheduler(m_manager.get(), m_runner.get());
    scheduler.check(time("2026-12-28 08:59:57"));
    scheduler.check(time("2026-12-28 08:59:59"));
    QVERIFY(!m_runner->isRunning("FAKE1"));
    scheduler.check(time("2026-12-28 09:00:01"));
    QVERIFY(m_runner->isRunning("FAKE1") && !m_runner->isRunning("FAKE2"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_runner->isRunning("FAKE1"), 10000);
    scheduler.check(time("2026-12-28 09:00:03"));
    scheduler.check(time("2026-12-28 08:59:59"));  // the clock was corrected
    scheduler.check(time("2026-12-28 09:00:01"));
    scheduler.check(time("2026-12-28 09:00:05"));
    QTest::qWait(100);
    QVERIFY(!m_runner->isRunning("FAKE1"));
    QCOMPARE(FakePhones::calls("FAKE1").filter("swipe").size(), 1);
}

void ScheduleTest::phones()
{
    store({every(10)});  // on all phones
    Scheduler scheduler(m_manager.get(), m_runner.get());
    QSignalSpy failed(&scheduler, &Scheduler::notStarted);
    QString error;
    QVERIFY(m_runner->start("FAKE3", loopOf({step("wait", {}, 1)}), &error));  // busy for 5 s
    scheduler.check(time("2026-12-28 09:09:59"));
    scheduler.check(time("2026-12-28 09:10:00"));
    for (const char *serial : {"FAKE1", "FAKE2", "FAKE4"})
        QCOMPARE(m_runner->status(serial).value("loop").toString(), QString("Swiper"));
    QCOMPARE(m_runner->status("FAKE3").value("loop").toString(), QString("test"));
    QCOMPARE(failed.size(), 0);  // that is normal
    m_runner->stop("FAKE3");
    for (const char *serial : {"FAKE1", "FAKE2", "FAKE3", "FAKE4"})
        QTRY_VERIFY_WITH_TIMEOUT(!m_runner->isRunning(serial), 10000);
}

void ScheduleTest::notStarted()
{
    Schedule gone = at("09:00"), noPhone = at("09:00");
    gone.loop = "Deleted";
    noPhone.serials = QStringList{"FAKE9"};
    store({gone, noPhone});
    Scheduler scheduler(m_manager.get(), m_runner.get());
    QSignalSpy failed(&scheduler, &Scheduler::notStarted);
    scheduler.check(time("2026-12-28 08:59:59"));
    scheduler.check(time("2026-12-28 09:00:00"));
    QCOMPARE(failed.size(), 2);
    QCOMPARE(failed[0][0].toString(), QString("Deleted"));
    QCOMPARE(failed[1][1].toString(), QString("FAKE9"));
    QCOMPARE(failed[1][2].toString(), QString("device not found"));
}

// After the computer was asleep.
void ScheduleTest::late()
{
    store({at("09:00")});
    Scheduler scheduler(m_manager.get(), m_runner.get());
    QSignalSpy failed(&scheduler, &Scheduler::notStarted);
    scheduler.check(time("2026-12-28 08:00:00"));
    scheduler.check(time("2026-12-28 11:00:30"));
    QCOMPARE(failed.size(), 1);
    QVERIFY(!m_runner->isRunning("FAKE1"));
    Schedule often = every(60);
    often.serials = QStringList{"FAKE1"};
    store({often});  // the one at 14:00 is recent enough
    scheduler.check(time("2026-12-28 14:00:30"));
    QCOMPARE(failed.size(), 1);
    QVERIFY(m_runner->isRunning("FAKE1"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_runner->isRunning("FAKE1"), 10000);
}

void ScheduleTest::onlyOne()
{
    store({at("09:00")});
    Scheduler first(m_manager.get(), m_runner.get());
    LoopRunner otherRunner(m_manager.get());
    Scheduler second(m_manager.get(), &otherRunner);
    for (Scheduler *s : {&first, &second}) {
        s->check(time("2026-12-28 08:59:59"));
        s->check(time("2026-12-28 09:00:00"));
    }
    QVERIFY(m_runner->isRunning("FAKE1") && !otherRunner.isRunning("FAKE1"));
    for (const char *serial : {"FAKE1", "FAKE2", "FAKE3", "FAKE4"})
        QTRY_VERIFY_WITH_TIMEOUT(!m_runner->isRunning(serial), 10000);
}

void ScheduleTest::window()
{
    ScheduleDialog dlg(m_manager.get());
    dlg.setStyleSheet(Theme::styleSheet());
    dlg.show();
    const auto button = [](QWidget *w, const QString &text) {
        for (QPushButton *b : w->findChildren<QPushButton *>())
            if (b->text() == text)
                return b;
        qFatal("There is no button %s", qPrintable(text));
    };
    const QString shots = qEnvironmentVariable("ANT_SHOTS");
    const auto inEditor = [&](const std::function<void(ScheduleEditor *)> &what) {
        QTimer::singleShot(100, &dlg, [what] {
            auto *e = qobject_cast<ScheduleEditor *>(QApplication::activeModalWidget());
            QVERIFY(e);
            what(e);
        });
    };
    inEditor([&](ScheduleEditor *e) {
        QVERIFY(button(e, "SAVE")->isEnabled());
        auto *times = e->findChildren<QLineEdit *>().value(0);
        for (QLineEdit *l : e->findChildren<QLineEdit *>())
            if (l->placeholderText() == "09:00, 18:30")
                times = l;
        times->setText("nonsense");
        QVERIFY(!button(e, "SAVE")->isEnabled());
        times->setText("07:00, 19:00");
        QVERIFY(button(e, "SAVE")->isEnabled());
        auto *phones = e->findChild<QListWidget *>();
        QCOMPARE(phones->count(), 4);
        for (int i = 0; i < 4; ++i)
            phones->item(i)->setCheckState(Qt::Unchecked);
        QVERIFY(!button(e, "SAVE")->isEnabled());
        phones->item(1)->setCheckState(Qt::Checked);
        if (!shots.isEmpty())
            e->grab().save(shots + "/schedule-editor.png");
        button(e, "SAVE")->click();
    });
    button(&dlg, "ADD")->click();
    QList<Schedule> list = ScheduleStore::load();
    QCOMPARE(list.size(), 1);
    QCOMPARE(list[0].serials, QStringList{"FAKE2"});
    QCOMPARE(list[0].times, QString("07:00, 19:00"));

    Schedule more = every(30, "09:00-17:00", 0x1f);
    more.loop = "Deleted";
    store({list[0], more});
    dlg.reload();
    auto *table = dlg.findChild<QTableWidget *>();
    QCOMPARE(table->rowCount(), 2);
    QCOMPARE(table->item(1, 2)->text(), QString("All connected"));
    table->item(1, 0)->setCheckState(Qt::Unchecked);
    QVERIFY(ScheduleStore::load()[0].on && !ScheduleStore::load()[1].on);
    QTRY_COMPARE(table->item(1, 4)->text(), QString("off"));
    if (!shots.isEmpty())
        dlg.grab().save(shots + "/schedule.png");

    table->selectRow(0);
    inEditor([&](ScheduleEditor *e) {
        QCOMPARE(e->schedule().times, QString("07:00, 19:00"));
        e->findChildren<QRadioButton *>()[1]->setChecked(true);
        button(e, "SAVE")->click();
    });
    button(&dlg, "CHANGE")->click();
    QVERIFY(ScheduleStore::load()[0].repeats);
    QCOMPARE(ScheduleStore::load()[0].serials, QStringList{"FAKE2"});

    table->selectRow(1);
    QTimer::singleShot(100, &dlg, [] {
        qobject_cast<QMessageBox *>(QApplication::activeModalWidget())->button(QMessageBox::Yes)->click();
    });
    button(&dlg, "DELETE")->click();
    QCOMPARE(ScheduleStore::load().size(), 1);
    QCOMPARE(ScheduleStore::load()[0].loop, QString("Swiper"));
}
