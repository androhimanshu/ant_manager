#include "LoopsTest.h"

#include "Fixture.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QTest>

static const QString kPage = "https://site.test/tools";

void LoopsTest::initTestCase()
{
    m_manager.reset(new DeviceManager);
    m_watcher.reset(new PageWatcher(m_manager.get()));
    m_runner.reset(new LoopRunner(m_manager.get()));
    m_manager->refreshAsync();
    QTRY_COMPARE_WITH_TIMEOUT(m_manager->snapshot().size(), 4, 10000);
    for (const char *serial : {"FAKE1", "FAKE2", "FAKE3", "FAKE4"})
        QTRY_VERIFY_WITH_TIMEOUT(m_manager->get(serial) && m_manager->get(serial)->online(), 10000);
}

void LoopsTest::init() { FakePhones::clear(); }

void LoopsTest::cleanupTestCase()
{
    m_runner.reset();
    m_watcher.reset();
    m_manager.reset();
}

// Until the page has loaded, its title is about:blank and then the address.
void LoopsTest::openWaitsForThePage()
{
    const Outcome o = run(*m_runner, loopOf({step("open", kPage), set("t", "{title}"), set("u", "{url}")}, 2));
    QCOMPARE(o.results, QStringList({"done", "done", "done"}));
    QCOMPARE(o.variables["t"], QString("Checker"));
    QCOMPARE(o.variables["u"], kPage);
}

void LoopsTest::openWithoutTitle()
{
    for (const char *url : {"https://site.test/untitled", "https://www.site.test/untitled/"}) {
        const Outcome o = run(*m_runner, loopOf({step("open", url), set("u", "{url}")}));
        QCOMPARE(o.results, QStringList({"done", "done"}));
        QCOMPARE(o.variables["u"], QString(url));
    }
}

void LoopsTest::anElseRuns()
{
    LoopStep site = step("if", "example.com");
    site.seconds = 1;
    const Outcome o = run(*m_runner, loopOf({step("open", kPage), step("tap", "Check transaction"), site, step("key"),
                                             step("else"), step("wait_text", "Confirmed"), step("end_if"), step("swipe")}));
    QCOMPARE(o.results.mid(0, 4), QStringList({"done", "done", "no", ""}));
    QCOMPARE(o.results[5], QString("done"));
    QVERIFY2(o.results[7] == "done", qPrintable(o.results.join(",") + ": " + o.doing));
    QVERIFY(FakePhones::calls("FAKE1").filter("key").isEmpty());
}

void LoopsTest::failing()
{
    LoopStep tap = step("tap", "Buy now");
    Outcome o = run(*m_runner, loopOf({step("open", kPage), tap, step("swipe")}));
    QCOMPARE(o.results, QStringList({"done", "failed", ""}));
    QVERIFY2(o.doing.contains("step 2") && o.doing.contains("not found"), qPrintable(o.doing));
    tap.onFail = "skip";
    o = run(*m_runner, loopOf({step("open", kPage), tap, step("swipe")}));
    QCOMPARE(o.results, QStringList({"done", "skipped", "done"}));
}

void LoopsTest::equalAndNotEqual_data()
{
    QTest::addColumn<QString>("value");
    QTest::addColumn<QString>("to");
    QTest::addColumn<bool>("equal");
    QTest::newRow("numbers") << "5" << "5.0" << true;
    QTest::newRow("other number") << "5" << "6" << false;
    QTest::newRow("capitals") << "Blue" << "blue" << true;
    QTest::newRow("another variable") << "Blue" << "{other}" << true;
    QTest::newRow("another variable, different") << "red" << "{other}" << false;
    QTest::newRow("built-in variable") << "1" << "{round}" << true;
    QTest::newRow("no value") << "" << "" << true;
    QTest::newRow("a value, not none") << "x" << "" << false;
}

void LoopsTest::equalAndNotEqual()
{
    QFETCH(QString, value);
    QFETCH(QString, to);
    QFETCH(bool, equal);
    const Outcome o = run(*m_runner, loopOf({set("other", "blue"), set("a", value), ifVariable("a", "is", to), step("end_if"),
                                             ifVariable("a", "not", to), step("end_if")}));
    QCOMPARE(o.error, QString());
    QCOMPARE(o.results[2], QString(equal ? "yes" : "no"));
    QCOMPARE(o.results[4], QString(equal ? "no" : "yes"));
}

void LoopsTest::onlyTheRightStepsRun()
{
    const Outcome o = run(*m_runner, loopOf({ifVariable("round", "is", "2"), set("log", "{log}y"), step("else"),
                                             set("log", "{log}n"), step("end_if")}, 3));
    QCOMPARE(o.variables["log"], QString("nyn"));
}

// Starts again at round 1, and variables keep their values.
void LoopsTest::rerun()
{
    const Outcome o = run(*m_runner, loopOf({set("n", "1", "add"), set("log", "{log}{round}"), step("rerun", "", 2)}));
    QCOMPARE(o.variables["n"], QString("3"));
    QCOMPARE(o.variables["log"], QString("111"));
    QVERIFY2(o.doing.contains("rerun 2 times"), qPrintable(o.doing));
}

// Once it has done so often enough, the loop goes on after it.
void LoopsTest::rerunInRounds()
{
    const Outcome o = run(*m_runner, loopOf({set("log", "{log}{round}"), step("rerun"), set("after", "1", "add")}, 3));
    QCOMPARE(o.variables["log"], QString("1123"));
    QCOMPARE(o.variables["after"], QString("3"));
}

void LoopsTest::rerunUntil()
{
    const Outcome o = run(*m_runner, loopOf({set("n", "1", "add"), ifVariable("n", "less", "3"), step("rerun", "", 50),
                                             step("end_if")}));
    QCOMPARE(o.variables["n"], QString("3"));
}

void LoopsTest::rerunCanBeStopped()
{
    QString error;
    QVERIFY(m_runner->start("FAKE1", loopOf({set("n", "1", "add"), step("rerun", "", 100000)}), &error));
    QTest::qWait(1500);
    QElapsedTimer t;
    t.start();
    m_runner->stop("FAKE1");
    QTRY_VERIFY_WITH_TIMEOUT(!m_runner->isRunning("FAKE1"), 3000);
    QVERIFY(t.elapsed() < 1000);
    QVERIFY2(m_runner->variables("FAKE1")["n"].toInt() < 10, "it runs without any pause");
}

static void save(const QString &name, const QList<LoopStep> &steps, int rounds = 1)
{
    QString error;
    QVERIFY2(LoopStore::save(loopOf(steps, rounds, name), &error), qPrintable(error));
}

// All its rounds run before the next step, with the same variables and tab.
void LoopsTest::anotherLoop()
{
    save("Inner", {set("log", "{log} {loop}{round}"), step("open", kPage), step("wait_text", "Check")}, 2);
    const Outcome o = run(*m_runner, loopOf({set("log", "a"), step("loop", "Inner"), set("log", "{log} {loop}{round}")}, 2, "Outer"));
    QCOMPARE(o.error, QString());
    QCOMPARE(o.results, QStringList({"done", "done", "done"}));
    QCOMPARE(o.variables["log"], QString("a Inner1 Inner2 Outer2"));
    QCOMPARE(FakePhones::calls("FAKE1").filter("open " + kPage).size(), 4);
    QVERIFY2(o.doing.startsWith("Finished, 2 rounds"), qPrintable(o.doing));
}

void LoopsTest::anotherLoopFails()
{
    save("Inner", {step("open", kPage), step("tap", "Buy now"), set("n", "9")}, 3);
    LoopStep inner = step("loop", "Inner");
    const LoopStep failed = [] { LoopStep s = step("if"); s.check = "failed"; return s; }();
    const QList<LoopStep> after{failed, set("n", "1"), step("end_if")};
    Outcome o = run(*m_runner, loopOf(QList<LoopStep>{inner} + after));
    QCOMPARE(o.results, QStringList({"failed", "", "", ""}));
    QVERIFY2(o.doing.contains("step 1 (Run the loop \"Inner\"): round 1, step 2 (Tap \"Buy now\")"), qPrintable(o.doing));
    inner.onFail = "skip";
    o = run(*m_runner, loopOf(QList<LoopStep>{inner} + after));
    QCOMPARE(o.results, QStringList({"skipped", "yes", "done", ""}));
    QCOMPARE(o.variables["n"], QString("1"));
}

void LoopsTest::anotherLoopIsStopped()
{
    LoopStep wait = step("wait");
    wait.seconds = 60;
    save("Inner", {set("in", "1"), wait});
    QString error;
    QVERIFY2(m_runner->start("FAKE1", loopOf({step("loop", "Inner"), set("n", "1")}), &error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(m_runner->status("FAKE1")["doing"].toString() == "\"Inner\", step 2 of 2: Wait 60 seconds", 5000);
    QCOMPARE(m_runner->status("FAKE1")["step"].toInt(), 1);  // of the outer loop
    m_runner->stop("FAKE1");
    QTRY_VERIFY_WITH_TIMEOUT(!m_runner->isRunning("FAKE1"), 3000);
    QCOMPARE(m_runner->variables("FAKE1")["n"], QString());
    QVERIFY(m_runner->status("FAKE1")["stopped"].toBool());
    QCOMPARE(m_runner->status("FAKE1")["results"].toArray().first().toString(), QString("stopped"));
}

void LoopsTest::loopsInLoops()
{
    save("C", {set("log", "{log}c")}, 2);
    save("B", {set("log", "{log}b"), step("loop", "C"), step("rerun")});
    const Outcome o = run(*m_runner, loopOf({set("log", ""), step("loop", "B"), step("loop", "C"), set("log", "{log}a")}, 1, "A"));
    QCOMPARE(o.error, QString());
    QCOMPARE(o.variables["log"], QString("bccbcccca"));
}

void LoopsTest::endlessLoopsAreRefused()
{
    save("X", {step("loop", "Y")});
    save("Y", {step("loop", "X")});
    save("Forever", {step("swipe")}, 0);
    const std::pair<Loop, const char *> loops[] = {
        {loopOf({step("loop", "X")}, 1, "Z"), "X > Y > X"},
        {loopOf({step("loop", "Y")}, 1, "X"), "X > Y > X"},
        {loopOf({step("loop", "X")}, 1, "X"), "can't run itself"},
        {loopOf({step("loop", "Forever")}), "until it is stopped"},
        {loopOf({step("loop", "Gone")}), "no loop named"},
        {loopOf({step("loop")}), "choose the loop"},
    };
    for (const auto &[loop, why] : loops) {
        QString error;
        QVERIFY(!m_runner->start("FAKE1", loop, &error));
        QVERIFY2(error.contains(why), qPrintable(error));
    }
}

void LoopsTest::anotherLoopNeedsVariables()
{
    save("Greet", {set("text", "Hello {person}")});
    QString error;
    QVERIFY(!m_runner->start("FAKE1", loopOf({step("loop", "Greet")}), &error));
    QVERIFY2(error.contains("Greet") && error.contains("person"), qPrintable(error));
    const Outcome o = run(*m_runner, loopOf({set("person", "Asha"), step("loop", "Greet"), ifVariable("text", "is", "Hello Asha"),
                                             step("end_if")}));
    QCOMPARE(o.error, QString());
    QCOMPARE(o.results[2], QString("yes"));
}

void LoopsTest::switchTab_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<int>("index");
    QTest::addColumn<QString>("title");
    QTest::newRow("address") << "b.org" << 1 << "Tab B";
    QTest::newRow("title") << "tab b" << 1 << "Tab B";
    QTest::newRow("second match") << "a.com" << 2 << "Tab A two";
    QTest::newRow("number") << "" << 2 << "Tab A";
    QTest::newRow("variable") << "{site}" << 1 << "Tab B";
}

void LoopsTest::switchTab()
{
    QFETCH(QString, text);
    QFETCH(int, index);
    QFETCH(QString, title);
    LoopStep tab = step("tab", text);
    tab.index = index;
    if (text.isEmpty())
        tab.from = "number";
    const Outcome o = run(*m_runner, loopOf({set("site", "b.org"), step("open", kPage), tab, step("wait", ""), set("t", "{title}")}));
    QCOMPARE(o.error, QString());
    QCOMPARE(o.results[2], QString("done"));
    QCOMPARE(o.variables["t"], title);
}

void LoopsTest::switchToMissingTab()
{
    const Outcome o = run(*m_runner, loopOf({step("tab", "nowhere.example"), step("swipe")}));
    QCOMPARE(o.results, QStringList({"failed", ""}));
    QVERIFY2(o.doing.contains("no open tab"), qPrintable(o.doing));
}

// Or every round would leave another tab.
void LoopsTest::openGoesBackToItsTab()
{
    const Outcome o = run(*m_runner, loopOf({step("open", kPage), step("tab", "b.org")}, 2));
    QCOMPARE(o.results, QStringList({"done", "done"}));
    const QStringList calls = FakePhones::calls("FAKE1");
    const int back = calls.indexOf("tab id=5");
    QVERIFY2(back > 0, qPrintable(calls.join(", ")));
    QVERIFY(calls[back - 1].startsWith("tab ") && calls[back + 1].startsWith("open "));
    QCOMPARE(calls.count("tab id=5"), 1);  // not before the first round
}

void LoopsTest::sounds()
{
    const Outcome o = run(*m_runner, loopOf({step("sound", "ping"), step("sound", "double", 2)}));
    QCOMPARE(o.results, QStringList({"done", "done"}));
    QCOMPARE(FakePhones::sounds(), QStringList({"ping", "double", "double"}));
}

void LoopsTest::onSeveralPhones()
{
    const QStringList phones{"FAKE1", "FAKE2", "FAKE3", "FAKE4"};
    QString error;
    for (const QString &p : phones)
        QVERIFY2(m_runner->start(p, loopOf({step("open", kPage), set("s", "{serial_no}"), set("c", "echo $ANT_SERIAL_NO", "command"),
                                                 ifVariable("serial_no", "is", p), set("same", "yes"), step("end_if"), step("swipe")}), &error), qPrintable(error));
    for (const QString &p : phones) {
        QTRY_VERIFY_WITH_TIMEOUT(!m_runner->isRunning(p), 20000);
        QCOMPARE(m_runner->variables(p)["s"], p);
        QCOMPARE(m_runner->variables(p)["c"], p);
        QCOMPARE(m_runner->variables(p)["same"], QString("yes"));
        QVERIFY(m_runner->status(p)["doing"].toString().startsWith("Finished"));
        QCOMPARE(FakePhones::calls(p).filter("swipe").size(), 1);
    }
}
