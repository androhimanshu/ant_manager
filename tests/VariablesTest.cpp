#include "VariablesTest.h"

#include "Fixture.h"
#include "Touch.h"

#include <QTest>

void VariablesTest::compare_data()
{
    QTest::addColumn<QString>("a");
    QTest::addColumn<QString>("b");
    QTest::addColumn<bool>("equal");
    QTest::newRow("same number") << "5" << "5" << true;
    QTest::newRow("same number, written differently") << "5" << "5.0" << true;
    QTest::newRow("other number") << "5" << "6" << false;
    QTest::newRow("same text") << "blue" << "blue" << true;
    QTest::newRow("capitals") << "Blue" << "blue" << true;
    QTest::newRow("spaces around") << " blue " << "blue" << true;
    QTest::newRow("other text") << "blue" << "red" << false;
    QTest::newRow("part of it") << "blue" << "blu" << false;
    QTest::newRow("both empty") << "" << "" << true;
    QTest::newRow("one empty") << "blue" << "" << false;
    QTest::newRow("number and text") << "5" << "five" << false;
}

void VariablesTest::compare()
{
    QFETCH(QString, a);
    QFETCH(QString, b);
    QFETCH(bool, equal);
    QCOMPARE(Variables::compare(a, "is", b), equal);
    QCOMPARE(Variables::compare(a, "not", b), !equal);
    QCOMPARE(Variables::compare(b, "is", a), equal);
}

void VariablesTest::lessAndMore()
{
    QVERIFY(Variables::compare("9", "less", "10"));  // not as text
    QVERIFY(Variables::compare("10", "more", "9"));
    QVERIFY(Variables::compare("5", "most", "5"));
    QVERIFY(Variables::compare("5", "least", "5"));
    QVERIFY(!Variables::compare("a", "less", "b"));
    QVERIFY(!Variables::compare("a", "more", "b"));
    QVERIFY(Variables::compare("Hello world", "has", "WORLD"));
    QVERIFY(Variables::compare("Hello world", "not_has", "moon"));
}

void VariablesTest::namesInText()
{
    const Variables::Map values{{"city", "New York"}, {"brace", "{city}"}};
    QCOMPARE(Variables::expand("To {city}, {City} and {{city}}", values), QString("To New York, New York and {city}"));
    QCOMPARE(Variables::expand("{brace}", values), QString("{city}"));  // not expanded again
    QCOMPARE(Variables::expandUrl("https://a.com/?q={city}", values), QString("https://a.com/?q=New%20York"));
}

void VariablesTest::stepsAreStored()
{
    LoopStep tab = step("tab", "example.com");
    tab.index = 2;
    LoopStep byNumber = step("tab");
    byNumber.from = "number";
    byNumber.index = 3;
    LoopStep close = tab, closeNumber = byNumber;
    close.type = closeNumber.type = "close_tab";
    LoopStep closeOpen = close;
    closeOpen.text.clear();
    closeOpen.from = "current";
    LoopStep named = step("open", "https://example.com/{a}");
    named.tabId = "news {round}";
    LoopStep ifTab = step("if", "news");
    ifTab.check = "not_tab";
    LoopStep closeNamed = step("close_tab", "news");
    closeNamed.from = "id";
    LoopStep area = step("tap_area");
    area.x = 5;
    area.width = area.height = 20;
    area.element = "button";
    LoopStep byId = step("tap_element");
    byId.id = "1f0c9a3e-2";
    byId.element = "button \"{x}\"";
    LoopStep ifId = byId;
    ifId.type = "if";
    ifId.check = "not_element";
    for (const LoopStep &s : {ifId, byId, area, step("rerun", "", 7), step("loop", "My {loop}"), tab, byNumber, close, closeNumber, closeOpen, named, closeNamed, ifTab, step("name_tab", "news {round}"), ifVariable("a", "is", "{b}"), ifVariable("a", "not", ""),
                              step("wait_battery", "50"), step("wait_captcha"), step("stop"), set("a", "Total:", "page")}) {
        const LoopStep back = LoopStep::fromJson(s.toJson());
        QCOMPARE(back.toJson(), s.toJson());
        QCOMPARE(back.describe(true), s.describe(true));
        QCOMPARE(back.problem(), QString());
    }
    QCOMPARE(LoopStep::fromJson(step("rerun", "", 7).toJson()).count, 7);
}

void VariablesTest::wrongStepsAreRefused()
{
    QVERIFY(!step("rerun", "", 0).problem().isEmpty());
    QVERIFY(!step("tab", "").problem().isEmpty());
    QVERIFY(!step("close_tab", "").problem().isEmpty());
    LoopStep tab = step("tab");
    tab.from = "number";
    tab.index = 0;
    QVERIFY(!tab.problem().isEmpty());
    tab.index = 1;
    tab.from = "current";  // only for closing
    QVERIFY(!tab.problem().isEmpty());
    // Loops from before tabs could be found in other ways: the text is an ID.
    QJsonObject old{{"type", "if"}, {"check", "tab"}, {"text", "news"}};
    QCOMPARE(LoopStep::fromJson(old).describe(), QString("If the tab with ID \"news\" is open"));
    LoopStep ifTab = step("if", "example.com");
    ifTab.check = "not_tab";
    QCOMPARE(LoopStep::fromJson(ifTab.toJson()).describe(), QString("If a tab with \"example.com\" is not open"));
    ifTab.text.clear();
    QVERIFY(!ifTab.problem().isEmpty());
    ifTab.from = "number";
    ifTab.index = 3;
    QVERIFY(ifTab.problem().isEmpty());
    QCOMPARE(LoopStep::fromJson(ifTab.toJson()).describe(), QString("If tab 3 is not open"));
    ifTab.index = 0;
    QVERIFY(!ifTab.problem().isEmpty());
    ifTab.index = 1;
    ifTab.from = "current";
    QVERIFY(!ifTab.problem().isEmpty());
    LoopStep named = step("open", "https://example.com");
    named.tabId = QString(61, 'a');
    QVERIFY(!named.problem().isEmpty());
    LoopStep noId = step("close_tab");
    noId.from = "id";
    QVERIFY(!step("name_tab").problem().isEmpty());
    QVERIFY(!step("name_tab", QString(61, 'a')).problem().isEmpty());
    QVERIFY(!noId.problem().isEmpty());
    QVERIFY(!ifVariable("a", "equals", "1").problem().isEmpty());
    LoopStep bad = step("tap_element");
    for (const char *id : {"", "1f0c9a3", "1F0C9A3E", "1f0c9a3e-0", "1f0c9a3e; reboot", "1f0c9a3e\n"}) {
        bad.id = id;
        QVERIFY2(!bad.problem().isEmpty(), id);
    }
    // Text from the page can't pass for an id or a state.
    const QJsonArray e = Touch::parseElements("5,6 link \"a id deadbeef\" area 0,0 to 9,9 (9x9) (covered by link \"id 0badc0de\") id 1f0c9a3e-12\n"
                                              "5,6 link \"a id deadbeef\" area 0,0 to 9,9 (9x9)\n"
                                              "5,6 link \"b\" area 0,0 to 9,9 (9x9) (selected) (disabled) id 1f0c9a3e (match 1 of 3)");
    QCOMPARE(e.size(), 3);
    QCOMPARE(e[0]["id"].toString(), QString("1f0c9a3e-12"));
    QCOMPARE(e[0]["state"].toString(), QString("covered"));
    QCOMPARE(e[0]["name"].toString(), QString("a id deadbeef"));
    QVERIFY(e[1]["id"].isNull());
    QCOMPARE(e[2]["id"].toString(), QString("1f0c9a3e"));
    QVERIFY(e[2]["selected"].toBool() && e[2]["disabled"].toBool());
    QVERIFY(!step("tap_area").problem().isEmpty());
    QVERIFY(!step("wait_battery", "101").problem().isEmpty());
    QVERIFY(!step("wait_battery", "low").problem().isEmpty());
    QVERIFY(!set("a", "", "page").problem().isEmpty());
    // A variable that no step sets is likely a typo.
    const QList<LoopStep> steps{ifVariable("colour", "is", ""), step("end_if")};
    QVERIFY(loopOf(steps).problem().contains("colour"));
    QCOMPARE(loopOf(QList<LoopStep>{set("colour", "")} + steps).problem(), QString());
}

void VariablesTest::anIfSpansItsSteps()
{
    const Loop l = loopOf({step("wait"), step("if"), step("if"), step("end_if"), step("else"), step("end_if"), step("wait")});
    const auto is = [](QPair<int, int> a, int first, int count) { return a.first == first && a.second == count; };
    QVERIFY(is(l.span(0), 0, 1));
    QVERIFY(is(l.span(1), 1, 5));
    QVERIFY(is(l.span(2), 2, 2));
    QVERIFY(is(l.span(6), 6, 1));
}

static void removeAll()
{
    for (const QString &name : LoopStore::names())
        LoopStore::remove(name);
}

void VariablesTest::importAndExport()
{
    QString error;
    Loop outer = loopOf({step("loop", "Inner"), step("type", "Grüße {x} \"quoted\""), step("command", "date")}, 3, "Outer");
    outer.popups = QStringList{"No, thanks"};
    QVERIFY(LoopStore::save(outer, &error));
    QVERIFY(LoopStore::save(loopOf({step("swipe")}, 1, "Inner"), &error));
    QVERIFY(LoopStore::save(loopOf({step("swipe")}, 1, "Unrelated"), &error));
    const QByteArray file = LoopStore::toFile({"Outer"}, &error);
    QVERIFY2(!file.isEmpty(), qPrintable(error));
    QVERIFY(!file.contains("Unrelated"));

    LoopStore::Imported in;
    QVERIFY(LoopStore::fromFile(file, &in, &error));  // they are all there
    QCOMPARE(in.same.size(), 2);
    QVERIFY(in.added.isEmpty());
    removeAll();
    QVERIFY(LoopStore::fromFile(file, &in, &error));
    QCOMPARE(LoopStore::names(), QStringList({"Inner", "Outer"}));
    QCOMPARE(in.commands, 1);
    Loop back;
    QVERIFY(LoopStore::load("Outer", &back, &error));
    QCOMPARE(back.toJson(), outer.toJson());
    removeAll();
}

void VariablesTest::importRenames()
{
    QString error;
    LoopStore::Imported in;
    QVERIFY(LoopStore::save(loopOf({step("loop", "Inner")}, 1, "Outer"), &error));
    QVERIFY(LoopStore::save(loopOf({step("swipe")}, 1, "Inner"), &error));
    const QByteArray file = LoopStore::toFile({"Outer"}, &error);
    QVERIFY(LoopStore::save(loopOf({step("wait")}, 9, "Inner"), &error));  // changed here since then
    QVERIFY(LoopStore::save(loopOf({step("wait")}, 9, "Outer"), &error));
    QVERIFY(LoopStore::fromFile(file, &in, &error));
    QCOMPARE(LoopStore::names(), QStringList({"Inner", "Inner (2)", "Outer", "Outer (2)"}));
    Loop l;
    QVERIFY(LoopStore::load("Inner", &l, &error));
    QCOMPARE(l.rounds, 9);  // not replaced
    QVERIFY(LoopStore::load("Outer (2)", &l, &error));
    QCOMPARE(l.steps[0].text, QString("Inner (2)"));  // the one it came with
    removeAll();
}

void VariablesTest::wrongFilesAreRefused()
{
    LoopStore::Imported in;
    const char *files[] = {"", "hello", "[]", "{}", R"({"loops": []})", R"({"loops": [{"name": "A", "steps": []}]})",
                           R"({"loops": [{"name": "Good", "steps": [{"type": "swipe"}]}, {"name": "", "steps": [{"type": "swipe"}]}]})",
                           R"({"loops": [{"name": "Good", "steps": [{"type": "swipe"}]}, {"name": "Bad", "steps": [{"type": "explode"}]}]})",
                           R"({"loops": [{"name": "A", "steps": [{"type": "swipe"}]}, {"name": "A", "steps": [{"type": "swipe"}]}]})"};
    for (const char *f : files) {
        QString error;
        QVERIFY2(!LoopStore::fromFile(f, &in, &error), f);
        QVERIFY(!error.isEmpty());
        QVERIFY(LoopStore::names().isEmpty());  // all or nothing
    }
    QString error;  // a loop file as it is in the folder
    QVERIFY(LoopStore::fromFile(R"({"name": "Alone", "steps": [{"type": "swipe"}]})", &in, &error));
    QCOMPARE(in.added, QStringList("Alone"));
    removeAll();
}
