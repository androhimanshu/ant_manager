#include "LoopsTest.h"

#include "Fixture.h"

#include <QElapsedTimer>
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
    QCOMPARE(o.results[7], QString("done"));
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
        QVERIFY2(m_runner->start(p, loopOf({step("open", kPage), set("s", "{serial}"), step("swipe")}), &error), qPrintable(error));
    for (const QString &p : phones) {
        QTRY_VERIFY_WITH_TIMEOUT(!m_runner->isRunning(p), 20000);
        QCOMPARE(m_runner->variables(p)["s"], p);
        QVERIFY(m_runner->status(p)["doing"].toString().startsWith("Finished"));
        QCOMPARE(FakePhones::calls(p).filter("swipe").size(), 1);
    }
}
