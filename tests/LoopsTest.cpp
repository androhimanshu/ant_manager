#include "LoopsTest.h"

#include "Fixture.h"
#include "RunHistory.h"

#include <QBuffer>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QRect>
#include <QRegularExpression>
#include <QSet>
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

void LoopsTest::closeTab()
{
    LoopStep first = step("close_tab");
    first.from = "number";
    first.index = 2;
    // The open tab, one behind it, one that is no longer there, and the first one left by number.
    const Outcome o = run(*m_runner, loopOf({step("open", kPage), step("tab", "b.org"), step("close_tab", "b.org"),
                                             set("t", "{title}"), step("close_tab", "a.com/{"), first, step("close_tab", "a.com")}));
    QCOMPARE(o.results, QStringList({"done", "done", "done", "done", "done", "done", "failed"}));
    QVERIFY2(o.doing.contains("no open tab"), qPrintable(o.doing));
    QVERIFY(!o.variables["t"].isEmpty() && o.variables["t"] != "Tab B");
}

void LoopsTest::closeOpenTab()
{
    LoopStep close = step("close_tab");
    close.from = "current";
    const Outcome o = run(*m_runner, loopOf({step("open", kPage), step("tab", "b.org"), close, set("t", "{title}"), step("tab", "b.org")}));
    QCOMPARE(o.results, QStringList({"done", "done", "done", "done", "failed"}));
    QVERIFY(!o.variables["t"].isEmpty() && o.variables["t"] != "Tab B");
    const QStringList calls = FakePhones::calls("FAKE1").filter("close_tab");
    QCOMPARE(calls.size(), 1);  // only that one
    QVERIFY2(calls[0].startsWith("close_tab id="), qPrintable(calls[0]));
}

void LoopsTest::tabsWithIds()
{
    auto openIn = [](const QString &url, const QString &id) {
        LoopStep s = step("open", url);
        s.tabId = id;
        return s;
    };
    auto byId = [](const QString &type, const QString &id) {
        LoopStep s = step(type, id);
        s.from = "id";
        return s;
    };
    const QString news = "https://news.test/", mail = "https://mail.test/", again = "https://news.test/2";
    const Outcome o = run(*m_runner, loopOf({step("open", kPage), openIn(news, "news"), set("which", "mail"), openIn(mail, "{which}"),
                                             byId("tab", " NEWS "), set("a", "{url}"),
                                             openIn(again, "news"), set("b", "{url}"),  // in the same tab
                                             byId("close_tab", "{which}"), set("c", "{url}"),
                                             step("open", kPage),  // in the loop's own tab
                                             byId("close_tab", "news"), byId("close_tab", "news")}));
    QCOMPARE(o.error, QString());
    QCOMPARE(o.results.mid(0, 12), QStringList(12, "done"));
    QCOMPARE(o.results[12], QString("failed"));
    QVERIFY2(o.doing.contains("no tab was opened with the ID"), qPrintable(o.doing));
    QCOMPARE(o.variables["a"], news);
    QCOMPARE(o.variables["b"], again);
    QCOMPARE(o.variables["c"], again);  // the tab with the other id was closed, not the open one
    const QStringList calls = FakePhones::calls("FAKE1");
    QCOMPARE(calls.filter("new tab").size(), 2);
    QCOMPARE(calls.filter("close_tab"), QStringList({"close_tab id=101", "close_tab id=100"}));
    QVERIFY(calls.contains("tab id=5"));

    // Another loop finds the tab too. If someone closed it, opening gets a new one and closing says so.
    QCOMPARE(run(*m_runner, loopOf({openIn(news, "news")})).results, QStringList("done"));
    QCOMPARE(run(*m_runner, loopOf({byId("tab", "news")})).results, QStringList("done"));
    LoopStep close = step("close_tab");
    close.from = "current";
    const Outcome gone = run(*m_runner, loopOf({close, byId("close_tab", "news")}));
    QCOMPARE(gone.results, QStringList({"done", "failed"}));
    QVERIFY2(gone.doing.contains("no longer open"), qPrintable(gone.doing));
}

void LoopsTest::nameOpenTab()
{
    auto ifTab = [](const QString &check, const QString &id) {
        LoopStep s = step("if", id);
        s.check = check;
        s.from = "id";
        return s;
    };
    LoopStep back = step("tab", "found"), close = step("close_tab", "found");
    back.from = close.from = "id";
    // Tab B stands for one that a tap opened.
    const Outcome o = run(*m_runner, loopOf({step("open", kPage), ifTab("tab", "found"), step("end_if"),
                                             step("tab", "b.org"), step("name_tab", "Found"), step("open", kPage),
                                             ifTab("tab", "found"), back, set("t", "{title}"), close, step("end_if"),
                                             ifTab("not_tab", "found"), step("end_if"), ifTab("tab", "found"), step("end_if")}));
    QCOMPARE(o.error, QString());
    QCOMPARE(o.results, QStringList({"done", "no", "", "done", "done", "done", "yes", "done", "done", "done", "", "yes", "", "no", ""}));
    QCOMPARE(o.variables["t"], QString("Tab B"));
    QCOMPARE(FakePhones::calls("FAKE1").filter("close_tab"), QStringList("close_tab id=9"));

    // Closed without its id, by the loop or by a person.
    LoopStep open = step("close_tab");
    open.from = "current";
    QCOMPARE(run(*m_runner, loopOf({step("tab", "a.com"), step("name_tab", "gone"), open, ifTab("not_tab", "gone"), step("end_if")})).results,
             QStringList({"done", "done", "done", "yes", ""}));
}

// Any tab, not only one that a step gave an ID.
void LoopsTest::ifTabIsOpen()
{
    auto ifTab = [](const QString &check, const QString &from, const QString &text, int number = 1) {
        LoopStep s = step("if", text);
        s.check = check;
        s.from = from;
        s.index = number;
        return s;
    };
    const auto results = [&](const QList<LoopStep> &checks) {
        QList<LoopStep> steps{step("open", kPage), set("site", "b.org")};
        for (const LoopStep &c : checks)
            steps << c << step("end_if");
        const Outcome o = run(*m_runner, loopOf(steps));
        QStringList answers;
        for (int i = 2; i < o.results.size(); i += 2)
            answers << o.results[i];
        return answers;
    };
    QCOMPARE(results({ifTab("tab", "text", "b.org"), ifTab("tab", "text", " TAB B "), ifTab("tab", "text", "{site}"),
                      ifTab("tab", "text", "nowhere.example"), ifTab("not_tab", "text", "nowhere.example"), ifTab("not_tab", "text", "b.org")}),
             QStringList({"yes", "yes", "yes", "no", "yes", "no"}));
    QCOMPARE(results({ifTab("tab", "number", "", 1), ifTab("tab", "number", "", 900), ifTab("not_tab", "number", "", 900),
                      ifTab("tab", "id", "b.org"), ifTab("not_tab", "id", "b.org")}),  // that is no ID
             QStringList({"yes", "no", "yes", "no", "yes"}));
    // It only looks: no tab is shown or closed.
    for (const QString &call : FakePhones::calls("FAKE1"))
        QVERIFY2(!call.startsWith("tab ") && !call.startsWith("close_tab"), qPrintable(call));
    // Gone after it is closed.
    QCOMPARE(run(*m_runner, loopOf({step("open", kPage), ifTab("tab", "text", "b.org"), step("close_tab", "b.org"), step("end_if"),
                                    ifTab("tab", "text", "b.org"), step("end_if")})).results,
             QStringList({"done", "yes", "done", "", "no", ""}));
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

void LoopsTest::readFromPage_data()
{
    QTest::addColumn<QString>("after");
    QTest::addColumn<QString>("value");  // empty = the step fails
    QTest::newRow("in the same text") << "Balance:" << "12.50 EUR";
    QTest::newRow("without the colon") << "balance" << "12.50 EUR";
    QTest::newRow("next to it") << "Price" << "$25.00";
    QTest::newRow("nothing after it") << "Transaction hash" << "";
    QTest::newRow("not on the page") << "Nowhere" << "";
    QTest::newRow("an IP address") << "Your address:" << "";
}

void LoopsTest::readFromPage()
{
    QFETCH(QString, after);
    QFETCH(QString, value);
    LoopStep read = set("v", after, "page");
    read.seconds = 1;
    const Outcome o = run(*m_runner, loopOf({step("open", kPage), read}));
    QCOMPARE(o.error, QString());
    QCOMPARE(o.results[1], QString(value.isEmpty() ? "failed" : "done"));
    QCOMPARE(o.variables["v"], value);
}

void LoopsTest::readWaits()
{
    // "Confirmed" comes a second after the tap, and what follows it is part of a later step.
    LoopStep read = set("v", "Conf", "page");
    const Outcome o = run(*m_runner, loopOf({step("open", kPage), step("tap", "Check transaction"), read, ifVariable("v", "is", "irmed"), step("end_if")}));
    QCOMPARE(o.results, QStringList({"done", "done", "done", "yes", ""}));
}

void LoopsTest::popups()
{
    const QString page = "https://site.test/popup";
    LoopStep tap = step("tap", "Check transaction");
    Outcome o = run(*m_runner, loopOf({step("open", page), tap}));
    QCOMPARE(o.results, QStringList({"done", "failed"}));
    Loop loop = loopOf({step("open", page), tap, step("wait_text", "Confirmed")});
    loop.popups = QStringList{"close offer", "No thanks"};  // the second is in front of the first
    FakePhones::clear();
    o = run(*m_runner, loop);
    QVERIFY2(o.results == QStringList({"done", "done", "done"}), qPrintable(o.doing));
    QCOMPARE(FakePhones::calls("FAKE1").filter("tap "), QStringList({"tap No thanks", "tap close offer", "tap Check transaction"}));
    // "Close offer details" is something else, so it is left alone.
    FakePhones::clear();
    loop.steps[0] = step("open", kPage);
    o = run(*m_runner, loop);
    QCOMPARE(FakePhones::calls("FAKE1").filter("tap "), QStringList({"tap Check transaction"}));
}

void LoopsTest::popupsOfAnotherLoop()
{
    save("Inner", {step("open", "https://site.test/popup"), step("tap", "Check transaction")});
    Loop outer = loopOf({step("loop", "Inner")}, 1, "Outer");
    outer.popups = QStringList{"No thanks", "Close offer"};
    const Outcome o = run(*m_runner, outer);
    QVERIFY2(o.results == QStringList("done"), qPrintable(o.doing));
    LoopStore::remove("Inner");
}

// Watches for a CAPTCHA for a second, and waits for a person.
static QList<LoopStep> ifCaptcha(double wait, const QString &onFail = "stop")
{
    LoopStep appears = step("if"), person = step("wait_captcha");
    appears.check = "captcha";
    appears.seconds = 1;
    person.seconds = wait;
    person.onFail = onFail;
    return {appears, person, step("else"), step("swipe"), step("end_if")};
}

void LoopsTest::captcha_data()
{
    QTest::addColumn<QString>("page");
    QTest::addColumn<bool>("waits");
    QTest::newRow("goes away") << "captcha-soon" << true;
    QTest::newRow("stays, but is ticked") << "captcha-ticked" << true;
    QTest::newRow("stays, but says that it is done") << "captcha-told" << true;
    QTest::newRow("only a link about them") << "captcha-mention" << false;
    QTest::newRow("none") << "tools" << false;
}

// The loop does nothing on the phone until a person has completed it.
void LoopsTest::captcha()
{
    QFETCH(QString, page);
    QFETCH(bool, waits);
    int asked = 0;
    const auto c = connect(m_runner.get(), &LoopRunner::personNeeded, this, [&] { ++asked; });
    QElapsedTimer t;
    t.start();
    const Outcome o = run(*m_runner, loopOf(QList<LoopStep>{step("open", "https://site.test/" + page)} + ifCaptcha(20) + QList<LoopStep>{step("tap", "Check transaction")}));
    disconnect(c);
    QVERIFY2(o.results == (waits ? QStringList({"done", "yes", "done", "", "", "", "done"})
                                 : QStringList({"done", "no", "", "", "done", "", "done"})), qPrintable(o.doing));
    QCOMPARE(asked, waits ? 1 : 0);
    if (waits)
        QVERIFY(t.elapsed() > 2000);
}

void LoopsTest::captchaNobodyComes()
{
    const auto test = [&](const QString &onFail) {
        FakePhones::clear();
        return run(*m_runner, loopOf(QList<LoopStep>{step("open", "https://site.test/captcha")} + ifCaptcha(2, onFail) + QList<LoopStep>{step("tap", "Check transaction")}));
    };
    const Outcome o = test("stop");
    QCOMPARE(o.results, QStringList({"done", "yes", "failed", "", "", "", ""}));
    QVERIFY2(o.doing.contains("nobody completed it within 2 s"), qPrintable(o.doing));
    QCOMPARE(FakePhones::calls("FAKE1").filter("tap "), QStringList());
    QCOMPARE(test("skip").results, QStringList({"done", "yes", "skipped", "", "", "", "done"}));
}

// Only the steps for it do anything about one.
void LoopsTest::captchaWithoutStep()
{
    int asked = 0;
    const auto c = connect(m_runner.get(), &LoopRunner::personNeeded, this, [&] { ++asked; });
    const Outcome o = run(*m_runner, loopOf({step("open", "https://site.test/captcha"), step("tap", "Check transaction"), step("swipe")}));
    disconnect(c);
    QCOMPARE(o.results, QStringList({"done", "done", "done"}));
    QCOMPARE(asked, 0);
}

// If the page still shows it, a person can say that it is done, and isn't asked again there.
void LoopsTest::captchaContinue()
{
    int asked = 0;
    const auto c = connect(m_runner.get(), &LoopRunner::personNeeded, this, [&](const QString &serial) {
        ++asked;
        m_runner->personIsDone(serial);
    });
    const Outcome o = run(*m_runner, loopOf(QList<LoopStep>{step("open", "https://site.test/captcha")} + ifCaptcha(20) + ifCaptcha(20), 2));
    disconnect(c);
    QVERIFY2(o.results == QStringList({"done", "yes", "done", "", "", "", "no", "", "", "done", ""}), qPrintable(o.doing));
    QCOMPARE(asked, 2);  // once in each round, as the page was opened again
}

void LoopsTest::stepNames()
{
    LoopStep s = step("tap", "Not on the page");
    s.seconds = 0;
    QVERIFY(!s.toJson().contains("label"));
    s.label = "Press the button";
    QCOMPARE(LoopStep::fromJson(s.toJson()).describe(), s.label);
    QCOMPARE(s.defaultName(), QString("Tap \"Not on the page\""));
    const Outcome o = run(*m_runner, loopOf({step("open", "https://site.test/tools"), s}));
    QCOMPARE(o.results, QStringList({"done", "failed"}));
    QVERIFY2(o.doing.contains("step 2 (Press the button)"), qPrintable(o.doing));
    s.label = QString(61, 'x');
    QVERIFY(s.problem().contains("60"));
    s.label = "two\nlines";
    QVERIFY(s.problem().contains("single line"));
}

void LoopsTest::addressLists()
{
    const QStringList two = {"https://a.com/x,y", "http://b.org/"};
    for (const char *text : {"https://a.com/x,y, http://b.org/", "https://a.com/x,y,http://b.org/", " https://a.com/x,y\nhttp://b.org/ ;", "https://a.com/x,y http://b.org/,"})
        QCOMPARE(LoopStep::addressList(text), two);
    QVERIFY(step("open_random", "").problem().contains("empty"));
    QVERIFY(step("open_random", "https://a.com, b.org").problem().contains("b.org"));
    QCOMPARE(step("open_random", "https://a.com/{x}, {y}").problem(), QString());
    QCOMPARE(step("open_random", "https://a.com, https://b.org").describe(), QString("Open one of 2 addresses at random"));
    const LoopStep back = LoopStep::fromJson(step("open_random", "https://a.com https://b.org").toJson());
    QCOMPARE(back.type + back.text, QString("open_randomhttps://a.com https://b.org"));
}

// Opens each of them sooner or later, and the Ifs know which one it was.
void LoopsTest::openRandom()
{
    const LoopStep random = step("open_random", "https://one.test/{round}, https://www.two.test/{round}");
    LoopStep is = step("if", "other.test, {random_site}"), isNot = step("if", "{random_site}"), wrong = step("if", "three.test, four.test");
    isNot.check = "not_site";
    is.seconds = isNot.seconds = wrong.seconds = 0;
    FakePhones::clear();
    const Outcome o = run(*m_runner, loopOf({random, is, step("else"), step("end_if"), isNot, step("else"), step("end_if"),
                                            wrong, step("else"), step("end_if")}, 12), "FAKE1", 90000);
    QCOMPARE(o.results, QStringList({"done", "yes", "", "", "no", "", "", "no", "", ""}));
    const QStringList opened = FakePhones::calls("FAKE1").filter("test/");
    QCOMPARE(opened.size(), 12);
    QVERIFY(!opened.filter("one.test/").isEmpty() && !opened.filter("two.test/").isEmpty());  // fails once in 2048 runs
    QVERIFY(opened.last().endsWith("/12"));
    QVERIFY(QStringList({"one.test", "two.test"}).contains(m_runner->variables("FAKE1").value("random_site")));
}

void LoopsTest::captchaStopped()
{
    QString error;
    QVERIFY(m_runner->start("FAKE1", loopOf(QList<LoopStep>{step("open", "https://site.test/captcha")} + ifCaptcha(20)), &error));
    QTRY_VERIFY_WITH_TIMEOUT(m_runner->status("FAKE1").value("captcha").toBool(), 10000);
    QVERIFY(m_runner->status("FAKE1").value("doing").toString().startsWith("CAPTCHA: complete it on the phone, "));
    m_runner->stop("FAKE1");
    QTRY_VERIFY_WITH_TIMEOUT(!m_runner->isRunning("FAKE1"), 3000);
    QVERIFY(m_runner->status("FAKE1").value("stopped").toBool() && !m_runner->status("FAKE1").value("captcha").toBool());
}

static LoopStep areaStep(const QRect &a, const QString &element = {})
{
    LoopStep s = step("tap_area");
    s.x = a.x();
    s.y = a.y();
    s.width = a.width();
    s.height = a.height();
    s.element = element;
    return s;
}

static QList<QPoint> taps()
{
    QList<QPoint> list;
    for (const QString &c : FakePhones::calls("FAKE1"))
        if (c.startsWith("tap ") && c.contains(','))
            list << QPoint(c.mid(4).section(',', 0, 0).toInt(), c.section(',', 1).toInt());
    return list;
}

void LoopsTest::tapArea()
{
    const QRect area(200, 1500, 400, 90), small(10, 1700, 3, 2);
    const Outcome o = run(*m_runner, loopOf({areaStep(area), areaStep(small)}, 25), "FAKE1", 60000);
    QVERIFY2(o.finished && o.doing.startsWith("Finished"), qPrintable(o.doing));
    const QList<QPoint> points = taps();
    QCOMPARE(points.size(), 50);
    QSet<int> columns;
    int left = 0, top = 0;
    for (int i = 0; i < points.size(); ++i) {
        QVERIFY((i % 2 ? small : area.adjusted(19, 19, -19, -19)).contains(points[i]));
        if (i % 2)
            continue;
        columns << points[i].x();
        left += points[i].x() < area.center().x();
        top += points[i].y() < area.center().y();
    }
    QVERIFY(columns.size() > 15);
    QVERIFY(left > 1 && left < 24 && top > 1 && top < 24);  // on all sides
}

void LoopsTest::tapElement()
{
    // It has moved a little since it was chosen, and something covers its left half.
    const Outcome o = run(*m_runner, loopOf({areaStep({520, 1210, 280, 100}, "button")}, 8), "FAKE1", 60000);
    QVERIFY2(o.doing.startsWith("Finished"), qPrintable(o.doing));
    const QList<QPoint> points = taps();
    QCOMPARE(points.size(), 8);
    for (const QPoint &p : points)
        QVERIFY(QRect(640, 1200, 140, 100).contains(p));
    // Not what is at another place, or something else.
    for (const LoopStep &s : {areaStep({500, 1900, 280, 100}, "button"), areaStep({500, 1200, 280, 100}, "link")}) {
        FakePhones::clear();
        const Outcome o = run(*m_runner, loopOf({s}));
        QVERIFY2(o.doing.contains("there is no"), qPrintable(o.doing));
        QVERIFY(taps().isEmpty());
    }
}

static LoopStep idStep(const QString &id)
{
    LoopStep s = step("tap_element");
    s.id = id;
    return s;
}

void LoopsTest::tapById()
{
    Outcome o = run(*m_runner, loopOf({idStep("1f0c9a3e"), idStep("00aa11bb-2")}));
    QVERIFY2(o.doing.startsWith("Finished"), qPrintable(o.doing));
    QCOMPARE(FakePhones::calls("FAKE1"), QStringList({"tap element 1f0c9a3e", "tap element 00aa11bb-2"}));
    o = run(*m_runner, loopOf({idStep("deadbeef")}));
    QVERIFY2(o.doing.contains("there is no element with the id deadbeef"), qPrintable(o.doing));
    // An older Chromium says something about coordinates instead.
    QFile old(qEnvironmentVariable("ANT_FAKE_DIR") + "/FAKE1.noids");
    QVERIFY(old.open(QIODevice::WriteOnly));
    old.close();
    o = run(*m_runner, loopOf({idStep("1f0c9a3e")}));
    QVERIFY(old.remove());
    QVERIFY2(o.doing.contains("no element IDs"), qPrintable(o.doing));
}

static LoopStep ifIdStep(const QString &check, const QString &id, double seconds)
{
    LoopStep s = step("if");
    s.check = check;
    s.id = id;
    s.seconds = seconds;
    return s;
}

void LoopsTest::ifId()
{
    run(*m_runner, loopOf({step("open", kPage)}));  // keys need Chromium in front
    // The runner's view of an If: the steps in it run or don't.
    auto swipes = [&](const LoopStep &s, qint64 *ms = nullptr) {
        FakePhones::clear();
        QElapsedTimer t;
        t.start();
        const Outcome o = run(*m_runner, loopOf({s, step("swipe"), step("else"), step("key"), step("end_if")}));
        if (ms)
            *ms = t.elapsed();
        const QStringList calls = FakePhones::calls("FAKE1");
        return !o.doing.startsWith("Finished") || calls.size() != 1 ? QString("wrong: ") + o.doing + calls.join(';')
               : calls[0].startsWith("swipe")                      ? QString("yes") : QString("no");
    };
    QCOMPARE(swipes(ifIdStep("element", "1f0c9a3e", 5)), QString("yes"));
    QCOMPARE(swipes(ifIdStep("element", "deadbeef", 0)), QString("no"));
    QCOMPARE(swipes(ifIdStep("not_element", "1f0c9a3e", 0)), QString("no"));
    QCOMPARE(swipes(ifIdStep("not_element", "deadbeef", 5)), QString("yes"));
    // It waits until the element appears, and no longer. "cafe0001" does that 1.5 s after it is first looked for.
    qint64 ms = 0;
    QCOMPARE(swipes(ifIdStep("element", "cafe0001", 20), &ms), QString("yes"));
    QVERIFY2(ms > 1400 && ms < 15000, qPrintable(QString::number(ms)));
    // Without ids, nothing is known about the element.
    QFile old(qEnvironmentVariable("ANT_FAKE_DIR") + "/FAKE1.noids");
    QVERIFY(old.open(QIODevice::WriteOnly));
    old.close();
    const QString yes = swipes(ifIdStep("element", "1f0c9a3e", 0)), no = swipes(ifIdStep("not_element", "1f0c9a3e", 0));
    QVERIFY(old.remove());
    QCOMPARE(yes, QString("no"));
    QCOMPARE(no, QString("no"));
}

void LoopsTest::screenStaysOn()
{
    QFile f(qEnvironmentVariable("ANT_FAKE_DIR") + "/FAKE1.awake");
    const auto asked = [&f] {
        QStringList l;
        if (f.open(QIODevice::ReadOnly))
            l = QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts);
        f.close();
        return l;
    };
    QTest::qWait(500);  // for the end of the loop before
    f.remove();
    LoopStep wait = step("wait");
    wait.seconds = 2;
    QString error;
    QVERIFY2(m_runner->start("FAKE1", loopOf({wait}), &error), qPrintable(error));
    QTRY_COMPARE_WITH_TIMEOUT(asked(), QStringList({"120"}), 1500);
    QVERIFY(m_runner->isRunning("FAKE1"));
    QTRY_VERIFY(!m_runner->isRunning("FAKE1"));
    QTRY_COMPARE(asked(), QStringList({"120", "0"}));
}

void LoopsTest::slowAnswer()
{
    int status = 0;
    const QJsonObject r = m_manager->touch("FAKE1", "tap", {{"text", "Far down"}}, "test", &status);
    QCOMPARE(status, 200);
    QVERIFY2(r["reply"].toString().endsWith("swipes: 9"), qPrintable(r["reply"].toString()));
}

void LoopsTest::setBattery(int level)
{
    QFile f(qEnvironmentVariable("ANT_FAKE_DIR") + "/FAKE1.battery");
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QByteArray::number(level));
    f.close();
    m_manager->refreshAsync();
    QTRY_COMPARE(m_manager->get("FAKE1")->battery, level);
}

void LoopsTest::battery()
{
    auto below = [](const QString &level) {
        LoopStep s = step("if", level);
        s.check = "battery";
        return s;
    };
    setBattery(15);
    const Outcome o = run(*m_runner, loopOf({below("20"), step("end_if"), below("15%"), step("end_if"), set("n", "50"), below("{n}"), step("end_if")}));
    QCOMPARE(o.results, QStringList({"yes", "", "no", "", "done", "yes", ""}));
    setBattery(80);
}

void LoopsTest::waitForBattery()
{
    setBattery(40);
    LoopStep wait = step("wait_battery", "60");
    wait.seconds = 1;
    Outcome o = run(*m_runner, loopOf({wait}));
    QVERIFY2(o.doing.contains("is at 40%"), qPrintable(o.doing));
    wait.seconds = 20;
    QString error;
    QVERIFY(m_runner->start("FAKE1", loopOf({wait}), &error));
    QTest::qWait(1500);
    QVERIFY(m_runner->isRunning("FAKE1"));
    setBattery(60);
    QTRY_VERIFY(!m_runner->isRunning("FAKE1"));
    QVERIFY(m_runner->status("FAKE1")["ok"].toBool());
    setBattery(80);
}

void LoopsTest::stopStep()
{
    Outcome o = run(*m_runner, loopOf({step("swipe"), step("stop"), step("swipe")}, 5));
    QCOMPARE(o.results, QStringList({"done", "done", ""}));
    QCOMPARE(o.doing, QString("Stopped by step 2 in round 1"));
    save("Inner", {step("stop")});
    o = run(*m_runner, loopOf({step("loop", "Inner"), step("swipe")}));  // it stops both
    QVERIFY2(o.doing.startsWith("Stopped by step 1 of \"Inner\""), qPrintable(o.doing));
    QCOMPARE(o.results[1], QString());
    LoopStore::remove("Inner");
}

void LoopsTest::history()
{
    QString error;
    QVERIFY(RunHistory::clear(&error));
    run(*m_runner, loopOf({step("swipe")}, 2, "Good"));
    run(*m_runner, loopOf({step("open", kPage), step("type", "my secret"), step("tap", "Buy now")}, 1, "Bad"));
    m_runner->setFailurePictures(false);
    run(*m_runner, loopOf({step("tap", "Buy now")}, 1, "No picture"));
    m_runner->setFailurePictures(true);
    QVERIFY(m_runner->start("FAKE1", loopOf({step("swipe")}, 1, "Test"), &error, {}, true));  // not in it
    QTRY_VERIFY(!m_runner->isRunning("FAKE1"));

    const QList<RunHistory::Entry> runs = RunHistory::entries();
    QCOMPARE(runs.size(), 3);
    QCOMPARE(runs[0].loop, QString("Good"));
    QCOMPARE(runs[0].result, QString("finished"));
    QCOMPARE(runs[0].round, 2);
    QVERIFY(!runs[0].picture);
    QCOMPARE(runs[1].result, QString("failed"));
    QVERIFY2(runs[1].summary.contains("step 3") && runs[1].summary.contains("not found"), qPrintable(runs[1].summary));
    QVERIFY(runs[1].picture);
    const QString path = RunHistory::picturePath(runs[1].id);
    QCOMPARE(QImage(path).size(), QSize(1080, 2400));
    QCOMPARE(QFileInfo(path).permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
    QVERIFY(!runs[2].picture);
    QVERIFY(RunHistory::clear(&error));
    QVERIFY(RunHistory::entries().isEmpty() && !QFileInfo::exists(path));
}

void LoopsTest::historyIsLimited()
{
    QString error;
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::red);
    QByteArray png;
    QBuffer buffer(&png);
    image.save(&buffer, "PNG");
    RunHistory::Entry e;
    e.started = e.ended = QDateTime::currentDateTime();
    QVERIFY(RunHistory::add(e, png, &error));
    const QString first = RunHistory::entries().first().id;
    QVERIFY(QFileInfo::exists(RunHistory::picturePath(first)));
    for (int i = 0; i < RunHistory::kKeep; ++i)
        QVERIFY(RunHistory::add(e, {}, &error));
    QCOMPARE(RunHistory::entries().size(), qsizetype(RunHistory::kKeep));
    QVERIFY(!QFileInfo::exists(RunHistory::picturePath(first)));
    QVERIFY(RunHistory::clear(&error));
}
