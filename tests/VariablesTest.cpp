#include "VariablesTest.h"

#include "Fixture.h"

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
    for (const LoopStep &s : {step("rerun", "", 7), step("loop", "My {loop}"), tab, byNumber, ifVariable("a", "is", "{b}"), ifVariable("a", "not", "")}) {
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
    LoopStep tab = step("tab");
    tab.from = "number";
    tab.index = 0;
    QVERIFY(!tab.problem().isEmpty());
    QVERIFY(!ifVariable("a", "equals", "1").problem().isEmpty());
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
