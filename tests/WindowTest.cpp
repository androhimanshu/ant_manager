#include "WindowTest.h"

#include "Fixture.h"
#include "ui/BlockPicker.h"
#include "ui/LoopsDialog.h"
#include "ui/PhoneChooser.h"
#include "ui/PhoneModule.h"
#include "RunHistory.h"
#include "ScreenVideo.h"
#include "ui/RunHistoryDialog.h"
#include "ui/ScreenPicker.h"
#include "ui/LiveScreen.h"
#include "ui/ScreensDialog.h"
#include "ui/StepDelegate.h"
#include "ui/StepList.h"
#include "ui/Theme.h"
#include "ui/TouchDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalSpy>
#include <QScrollBar>
#include <QSpinBox>
#include <QTableWidget>
#include <QAbstractItemView>
#include <QScreen>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>
#include <QWheelEvent>

static const QString kExample = "Wait Press If Swipe Tap Else End Rerun";

void WindowTest::initTestCase()
{
    LoopStep site = step("if", "example.com");
    site.seconds = 1;
    QString error;
    QVERIFY2(LoopStore::save(loopOf({step("open", "https://site.test/tools"), step("tap", "Check transaction"), site, step("key"),
                                     step("else"), step("wait_text", "Confirmed"), step("end_if")}, 1, "Checker"), &error),
             qPrintable(error));
    m_manager.reset(new DeviceManager);
    m_watcher.reset(new PageWatcher(m_manager.get()));
    m_runner.reset(new LoopRunner(m_manager.get()));
    m_server.reset(new ApiServer(m_manager.get(), m_runner.get()));
    m_notifier.reset(new Notifier);
    m_window.reset(new MainWindow(m_manager.get(), m_server.get(), m_runner.get(), m_notifier.get()));
    m_window->show();
    QVERIFY(QTest::qWaitForWindowActive(m_window.get()));
    QTest::qWait(100);  // it takes the focus once more
    QTRY_VERIFY_WITH_TIMEOUT(m_manager->get("FAKE1") && m_manager->get("FAKE1")->online(), 10000);
}

void WindowTest::init()
{
    for (QPushButton *b : m_window->findChildren<QPushButton *>())
        if (b->text() == "LOOPS")
            b->click();
    QTRY_VERIFY(m_dialog = m_window->findChild<LoopsDialog *>());
    m_steps = nullptr;
    for (QListWidget *l : m_dialog->findChildren<QListWidget *>()) {
        if (l->objectName() == "loops")
            m_names = l;
        if (auto *s = dynamic_cast<StepList *>(l))
            m_steps = s;
    }
    QVERIFY(m_names && m_steps);
    // Or it gets no focus and no shortcuts. The main window can still take it back at first.
    QTRY_VERIFY((m_dialog->activateWindow(), QTest::qWait(60), QApplication::activeWindow() == m_dialog));
    button("NEW")->click();
    QCOMPARE(m_steps->count(), 0);
}

void WindowTest::cleanup()
{
    if (!m_dialog)
        return;
    QTimer::singleShot(200, this, [] {  // it asks about the unsaved loop
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
            if (auto *discard = box->button(QMessageBox::Discard))
                discard->click();
    });
    m_dialog->close();
    QTest::qWait(300);
    delete m_window->findChild<LoopsDialog *>();
    m_dialog = nullptr;
}

void WindowTest::cleanupTestCase()
{
    m_window.reset();
    m_notifier.reset();
    m_server.reset();
    m_runner.reset();
    m_watcher.reset();
    m_manager.reset();
}

QPushButton *WindowTest::button(const QString &text) const
{
    for (QPushButton *b : m_dialog->findChildren<QPushButton *>())
        if (b->text() == text)
            return b;
    qFatal("There is no button %s", qPrintable(text));
}

BlockPicker *WindowTest::picker() const
{
    button("ADD STEP")->click();
    for (BlockPicker *p : m_dialog->findChildren<BlockPicker *>())
        if (p->isVisible())
            return p;
    qFatal("ADD STEP shows nothing");
}

void WindowTest::add(const QString &name)
{
    if (!picker()->choose(name))
        qFatal("There is no step %s", qPrintable(name));
    // Desktops give the focus back to the window. Here nothing does, and losing it later would end a drag.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QCoreApplication::processEvents();
    if (!QApplication::activeModalWidget())
        QTRY_VERIFY((m_dialog->activateWindow(), QCoreApplication::processEvents(), QApplication::activeWindow() == m_dialog));
}

void WindowTest::addExample()
{
    for (const char *name : {"Wait", "Press a key", "If / else", "Swipe", "Tap coordinates"})
        add(name);
    m_steps->setCurrentRow(m_steps->count() - 1);
    add("Rerun the loop");
    QCOMPARE(list(), kExample);
    m_steps->setFocus();
}

QString WindowTest::list() const
{
    QStringList words;
    for (int i = 0; i < m_steps->count(); ++i)
        words << m_steps->item(i)->text().section(' ', 0, 0);
    return words.join(' ');
}

QPoint WindowTest::at(int row, int dy) const { return {150, m_steps->visualItemRect(m_steps->item(row)).center().y() + dy}; }

static void send(QWidget *w, QEvent::Type type, QPoint p)
{
    QMouseEvent e(type, p, w->mapToGlobal(p), type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                  type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w, &e);
}

void WindowTest::press(QPoint p)
{
    m_steps->setFocus();
    send(m_steps->viewport(), QEvent::MouseButtonPress, p);
}
void WindowTest::move(QPoint p) { send(m_steps->viewport(), QEvent::MouseMove, p); }
void WindowTest::release(QPoint p) { send(m_steps->viewport(), QEvent::MouseButtonRelease, p); }

void WindowTest::drag_data()
{
    QTest::addColumn<int>("from");
    QTest::addColumn<int>("to");
    QTest::addColumn<int>("dy");  // from the middle of that row
    QTest::addColumn<QString>("result");
    QTest::addColumn<int>("row");  // where the dragged step is then
    QTest::newRow("down") << 0 << 1 << 9 << "Press Wait If Swipe Tap Else End Rerun" << 1;
    QTest::newRow("up") << 7 << 0 << -9 << "Rerun Wait Press If Swipe Tap Else End" << 0;
    QTest::newRow("an If takes its steps along") << 2 << 0 << -9 << "If Swipe Tap Else End Wait Press Rerun" << 0;
    QTest::newRow("an If to the end") << 2 << 7 << 9 << "Wait Press Rerun If Swipe Tap Else End" << 3;
    QTest::newRow("a step into the If") << 1 << 3 << 0 << "Wait If Swipe Press Tap Else End Rerun" << 3;
    QTest::newRow("between two rows") << 0 << 2 << 18 << "Press If Swipe Wait Tap Else End Rerun" << 3;
    QTest::newRow("Else moves alone") << 5 << 3 << -9 << "Wait Press If Else Swipe Tap End Rerun" << 3;
    QTest::newRow("not far enough") << 1 << 1 << 12 << kExample << 1;
}

void WindowTest::drag()
{
    QFETCH(int, from);
    QFETCH(int, to);
    QFETCH(int, dy);
    QFETCH(QString, result);
    QFETCH(int, row);
    addExample();
    const QPoint a = at(from), b = at(to, dy);
    press(a);
    for (int i = 1; i <= 8; ++i) {
        move(a + (b - a) * i / 8);
        QTest::qWait(10);
    }
    QCOMPARE(list(), kExample);  // nothing is moved before the end
    release(b);
    QCOMPARE(list(), result);  // and then at once
    QCOMPARE(m_steps->currentRow(), row);  // still selected, for editing it
    QCOMPARE(m_steps->selectedItems(), QList<QListWidgetItem *>{m_steps->item(row)});
    QTest::qWait(500);
    QCOMPARE(list(), result);
}

void WindowTest::click(int row, Qt::KeyboardModifiers modifiers)
{
    m_steps->setFocus();
    QTest::mouseClick(m_steps->viewport(), Qt::LeftButton, modifiers, at(row));
}

QList<int> WindowTest::selected() const { return m_steps->selectedRows(); }

void WindowTest::dragSeveral_data()
{
    QTest::addColumn<QList<int>>("rows");
    QTest::addColumn<int>("from");
    QTest::addColumn<int>("to");
    QTest::addColumn<int>("dy");
    QTest::addColumn<QString>("result");
    QTest::addColumn<QList<int>>("then");  // selected
    const QList<int> two{0, 1};
    QTest::newRow("next to each other") << two << 0 << 5 << 9 << "If Swipe Tap Else End Wait Press Rerun" << QList<int>{5, 6};
    QTest::newRow("held by the last one") << two << 1 << 7 << 9 << "If Swipe Tap Else End Rerun Wait Press" << QList<int>{6, 7};
    QTest::newRow("apart, they gather") << QList<int>{0, 7} << 7 << 2 << 9 << "Press Wait Rerun If Swipe Tap Else End" << QList<int>{1, 2};
    QTest::newRow("apart, to the top") << QList<int>{1, 7} << 1 << 0 << -9 << "Press Rerun Wait If Swipe Tap Else End" << QList<int>{0, 1};
    QTest::newRow("an If takes its steps along") << QList<int>{1, 2} << 1 << 7 << 9 << "Wait Rerun Press If Swipe Tap Else End" << QList<int>{2, 3};
    QTest::newRow("into an If") << two << 0 << 2 << 0 << "If Swipe Wait Press Tap Else End Rerun" << QList<int>{2, 3};
    QTest::newRow("one that isn't selected") << two << 7 << 0 << -9 << "Rerun Wait Press If Swipe Tap Else End" << QList<int>{0};
}

void WindowTest::dragSeveral()
{
    QFETCH(QList<int>, rows);
    QFETCH(int, from);
    QFETCH(int, to);
    QFETCH(int, dy);
    QFETCH(QString, result);
    QFETCH(QList<int>, then);
    addExample();
    click(rows[0]);
    for (int row : rows.mid(1))
        click(row, Qt::ControlModifier);
    QCOMPARE(selected(), rows);
    const QPoint a = at(from), b = at(to, dy);
    press(a);
    for (int i = 1; i <= 8; ++i) {
        move(a + (b - a) * i / 8);
        QTest::qWait(10);
    }
    QTest::qWait(150);
    const QString shots = qEnvironmentVariable("ANT_SHOTS");
    if (!shots.isEmpty() && rows == QList<int>{0, 7})
        m_dialog->grab().save(shots + "/several.png");
    QCOMPARE(list(), kExample);
    release(b);
    QCOMPARE(list(), result);
    QCOMPARE(selected(), then);
    QVERIFY(then.contains(m_steps->currentRow()));
    QTest::qWait(400);
    QTest::keyClick(m_steps, Qt::Key_Z, Qt::ControlModifier);  // one change
    QCOMPARE(list(), kExample);
}

void WindowTest::severalSelected()
{
    addExample();
    click(1);
    click(4, Qt::ShiftModifier);
    QCOMPARE(selected(), QList<int>({1, 2, 3, 4}));
    // Esc puts them back, and they stay selected.
    press(at(1));
    move(at(7));
    QVERIFY(m_steps->isDragging());
    QTest::keyClick(m_steps, Qt::Key_Escape);
    release(at(7));
    QCOMPARE(list(), kExample);
    QCOMPARE(selected(), QList<int>({1, 2, 3, 4}));
    // A click on one of them selects only that. There is always one, for editing it.
    click(3);
    QCOMPARE(selected(), QList<int>{3});
    QCOMPARE(m_steps->currentRow(), 3);
    click(3, Qt::ControlModifier);
    QCOMPARE(selected(), QList<int>{3});
    click(0, Qt::ControlModifier);
    click(0, Qt::ControlModifier);
    QCOMPARE(selected(), QList<int>{3});
    QCOMPARE(m_steps->currentRow(), 3);

    // The buttons are for all of them.
    click(0);
    click(1, Qt::ControlModifier);
    QVERIFY(!button("UP")->isEnabled());
    button("DOWN")->click();
    QCOMPARE(list(), QString("If Wait Press Swipe Tap Else End Rerun"));
    QCOMPARE(selected(), QList<int>({1, 2}));
    button("UP")->click();
    QCOMPARE(list(), kExample);
    button("DUPLICATE")->click();
    QCOMPARE(list(), "Wait Press " + kExample);
    QCOMPARE(selected(), QList<int>({2, 3}));
    button("REMOVE")->click();
    QCOMPARE(list(), kExample);
    QCOMPARE(selected().size(), 1);
    click(2);
    click(3, Qt::ControlModifier);
    button("REMOVE")->click();  // the If with its other parts, and only the selected step in it
    QCOMPARE(list(), QString("Wait Press Tap Rerun"));
    // Naming one of them keeps the others selected.
    click(0);
    click(2, Qt::ShiftModifier);
    QTest::keyClick(m_steps, Qt::Key_F2);
    QTest::keyClicks(QApplication::focusWidget(), "Mine");
    QCOMPARE(m_steps->item(2)->text(), QString("Mine"));
    QCOMPARE(selected(), QList<int>({0, 1, 2}));
    m_steps->setFocus();
    QTest::keyClick(m_steps, Qt::Key_A, Qt::ControlModifier);
    button("REMOVE")->click();
    QCOMPARE(m_steps->count(), 0);
}

void WindowTest::dragAnimates()
{
    addExample();
    m_steps->setCurrentRow(0);
    QTest::qWait(50);
    auto picture = [&] { return m_steps->viewport()->grab().toImage(); };
    auto frames = [&](QImage *last) {
        int n = 0;
        for (int i = 0; i < 50; ++i) {
            QTest::qWait(12);
            const QImage now = picture();
            n += now != *last;
            *last = now;
        }
        return n;
    };
    QImage last = picture();
    press(at(0));
    move(at(0, 90));
    QVERIFY(m_steps->isDragging());
    QVERIFY(frames(&last) >= 4);  // the others slide apart
    release(at(0, 90));
    QVERIFY(frames(&last) >= 2);  // and it slides into its place
    QCOMPARE(m_steps->selectedItems(), QList<QListWidgetItem *>{m_steps->item(3)});  // not the one under the mouse
    // In the end it looks as if it had always been there.
    button("UP")->click();
    button("DOWN")->click();
    QTest::qWait(50);
    QCOMPARE(picture(), last);
}

void WindowTest::dragCancelled_data()
{
    QTest::addColumn<QString>("how");
    QTest::newRow("Esc") << "esc";
    QTest::newRow("losing focus") << "focus";
}

void WindowTest::dragCancelled()
{
    QFETCH(QString, how);
    addExample();
    press(at(0));
    move(at(3));
    QVERIFY(m_steps->isDragging());
    if (how == "esc")
        QTest::keyClick(m_steps, Qt::Key_Escape);
    else
        button("SAVE")->setFocus();
    QVERIFY(!m_steps->isDragging());
    release(at(3));
    QTest::qWait(400);
    QCOMPARE(list(), kExample);
    QCOMPARE(m_steps->currentRow(), 0);
    QVERIFY(m_dialog->isVisible());
}

void WindowTest::clicksStillSelect()
{
    addExample();
    press(at(1));
    move(at(1) + QPoint(2, 1));
    QVERIFY(!m_steps->isDragging());
    release(at(1));
    QCOMPARE(m_steps->currentRow(), 1);
    // Also while a dropped step is still sliding.
    press(at(0));
    move(at(0, 40));
    release(at(0, 40));
    press(at(4));
    release(at(4));
    QCOMPARE(m_steps->currentRow(), 4);
}

void WindowTest::dragCanBeTurnedOff()
{
    auto box = [&]() -> QCheckBox * {
        for (QCheckBox *b : m_dialog->findChildren<QCheckBox *>())
            if (b->text() == "Drag steps")
                return b;
        return nullptr;
    };
    QVERIFY(box());
    QVERIFY(box()->isChecked());
    addExample();
    box()->click();
    press(at(0));
    move(at(1));
    move(at(3));
    QVERIFY(!m_steps->isDragging());
    release(at(3));
    QCOMPARE(list(), kExample);
    QCOMPARE(m_steps->currentRow(), 0);  // nor are the steps on the way selected
    button("DOWN")->click();
    QCOMPARE(list(), "Press Wait If Swipe Tap Else End Rerun");
    QVERIFY(!Config::load().dragSteps);
    cleanup();
    init();  // the window is made anew, and still knows it
    QVERIFY(!box()->isChecked());
    addExample();
    press(at(0));
    move(at(3));
    QVERIFY(!m_steps->isDragging());
    release(at(3));
    box()->click();
    QVERIFY(Config::load().dragSteps);
    press(at(0));
    move(at(3));
    QVERIFY(m_steps->isDragging());
    release(at(3));
    QVERIFY(list() != kExample);
}

void WindowTest::dragScrolls()
{
    for (int i = 0; i < 60; ++i)
        add(i == 59 ? "Swipe" : "Wait");
    const int last = m_steps->count() - 1;
    m_steps->scrollToBottom();
    QTest::qWait(50);
    const int bottom = m_steps->verticalScrollBar()->value();
    QVERIFY(bottom > 0);
    const QPoint top(150, 2);
    press(at(last));
    move(top);
    QTRY_VERIFY_WITH_TIMEOUT(m_steps->verticalScrollBar()->value() < bottom - 200, 5000);
    release(top);
    const int now = m_steps->verticalScrollBar()->value();
    QTest::qWait(500);
    QCOMPARE(m_steps->verticalScrollBar()->value(), now);  // the list does not jump
    QVERIFY(m_steps->item(m_steps->currentRow())->text().startsWith("Swipe"));
    QVERIFY(m_steps->currentRow() < last && m_steps->count() == last + 1);
}

void WindowTest::duplicate()
{
    addExample();
    m_steps->setCurrentRow(0);
    button("DUPLICATE")->click();
    QCOMPARE(list(), "Wait " + kExample);
    QCOMPARE(m_steps->currentRow(), 1);
    m_steps->setCurrentRow(3);
    button("DUPLICATE")->click();
    QCOMPARE(list(), QString("Wait Wait Press If Swipe Tap Else End If Swipe Tap Else End Rerun"));
    QCOMPARE(m_steps->currentRow(), 8);
    m_steps->setCurrentRow(6);  // an Else alone would break the loop, so this copies its If too
    button("DUPLICATE")->click();
    QCOMPARE(m_steps->count(), 19);
}

void WindowTest::keys()
{
    addExample();
    m_steps->setCurrentRow(0);
    QTest::keyClick(m_steps, Qt::Key_Down, Qt::AltModifier);
    QCOMPARE(list(), QString("Press Wait If Swipe Tap Else End Rerun"));
    QTest::keyClick(m_steps, Qt::Key_Up, Qt::AltModifier);
    QCOMPARE(list(), kExample);
    // Also in the middle of a drag, which that ends.
    press(at(0));
    move(at(3));
    QTest::keyClick(m_steps, Qt::Key_D, Qt::ControlModifier);
    QVERIFY(!m_steps->isDragging());
    release(at(3));
    QCOMPARE(list(), "Wait " + kExample);
}

void WindowTest::limit()
{
    addExample();
    for (int i = 0; i < Loop::kMaxSteps; ++i) {
        m_steps->setCurrentRow(0);
        button("DUPLICATE")->click();
    }
    QCOMPARE(m_steps->count(), int(Loop::kMaxSteps));
}

void WindowTest::undoAndRedo()
{
    QVERIFY(!button("UNDO")->isEnabled());
    addExample();
    m_steps->setCurrentRow(2);
    button("REMOVE")->click();  // the If with its Else and End if
    QCOMPARE(list(), QString("Wait Press Swipe Tap Rerun"));
    QTest::keyClick(m_steps, Qt::Key_Z, Qt::ControlModifier);
    QCOMPARE(list(), kExample);
    QCOMPARE(m_steps->currentRow(), 2);
    QTest::keyClick(m_steps, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    QCOMPARE(list(), QString("Wait Press Swipe Tap Rerun"));
    button("UNDO")->click();
    press(at(0));  // a drag is one change
    move(at(1, 9));
    release(at(1, 9));
    QCOMPARE(list(), QString("Press Wait If Swipe Tap Else End Rerun"));
    QVERIFY(!button("REDO")->isEnabled());  // that would no longer fit
    QTest::qWait(400);
    button("UNDO")->click();
    QCOMPARE(list(), kExample);
    while (button("UNDO")->isEnabled())
        button("UNDO")->click();
    QCOMPARE(m_steps->count(), 0);
    QVERIFY(!button("SAVE")->isEnabled());  // nothing is left to save
    while (button("REDO")->isEnabled())
        button("REDO")->click();
    QCOMPARE(list(), QString("Press Wait If Swipe Tap Else End Rerun"));
    QVERIFY(button("SAVE")->isEnabled());
}

void WindowTest::undoTyping()
{
    add("Tap text");
    auto *text = qobject_cast<QLineEdit *>(QApplication::focusWidget());
    QVERIFY(text);
    QTest::keyClicks(text, "Hello");
    QCOMPARE(m_steps->item(0)->text(), QString("Tap \"Hello\""));
    QTest::keyClick(text, Qt::Key_Z, Qt::ControlModifier);  // the whole word, from inside the field
    QCOMPARE(m_steps->item(0)->text(), QString("Tap \"\""));
    QCOMPARE(text->text(), QString());
    QTest::keyClick(text, Qt::Key_Y, Qt::ControlModifier);
    QCOMPARE(text->text(), QString("Hello"));
    QTest::keyClicks(text, " you");
    QTest::qWait(1700);  // after a break it is another change
    QTest::keyClicks(text, "!");
    button("UNDO")->click();
    QCOMPARE(text->text(), QString("Hello you"));
    button("UNDO")->click();
    QCOMPARE(text->text(), QString("Hello"));
}

void WindowTest::stepNames()
{
    add("Swipe");
    const QString usual = m_steps->item(0)->text();
    QTest::keyClick(m_dialog, Qt::Key_F2);
    auto *name = qobject_cast<QLineEdit *>(QApplication::focusWidget());
    QVERIFY(name);
    QCOMPARE(name->placeholderText(), usual);
    QTest::keyClicks(name, "Go to the prices");
    QCOMPARE(m_steps->item(0)->text(), QString("Go to the prices"));
    QCOMPARE(m_steps->item(0)->toolTip(), usual);
    button("DUPLICATE")->click();
    QCOMPARE(m_steps->item(1)->text(), QString("Go to the prices"));
    button("UNDO")->click();
    m_steps->setCurrentRow(0);
    name->clear();
    QTest::keyClicks(name, " ");  // counts as none
    QCOMPARE(m_steps->item(0)->text(), usual);
    // An Else has none.
    add("If / else");
    QVERIFY(name->isVisible());
    m_steps->setCurrentRow(2);
    QVERIFY(m_steps->item(2)->text() == "Else" && !name->isVisible());
}

void WindowTest::undoSettings()
{
    m_names->setCurrentItem(m_names->findItems("Checker", Qt::MatchExactly).value(0));
    QVERIFY(!button("UNDO")->isEnabled());
    QCheckBox *endless = nullptr;
    for (QCheckBox *c : m_dialog->findChildren<QCheckBox *>())
        if (c->text() == "Until I stop it")
            endless = c;
    QVERIFY(endless);
    endless->click();
    QVERIFY(button("SAVE")->isEnabled());
    button("SAVE")->click();
    QVERIFY(button("UNDO")->isEnabled());  // also after saving
    button("UNDO")->click();
    QVERIFY(!endless->isChecked());
    QVERIFY(button("SAVE")->isEnabled());
    button("SAVE")->click();
    Loop loop;
    QString error;
    QVERIFY(LoopStore::load("Checker", &loop, &error));
    QCOMPARE(loop.rounds, 1);
    button("NEW")->click();
    QVERIFY(!button("UNDO")->isEnabled());  // it was about the other loop
}

void WindowTest::inPicker(const std::function<void(ScreenPicker *, PhoneScreen *)> &what)
{
    QTimer::singleShot(0, this, [what] {
        ScreenPicker *picker = nullptr;
        QTRY_VERIFY(picker = qobject_cast<ScreenPicker *>(QApplication::activeModalWidget()));
        QTRY_VERIFY(picker->findChild<QListWidget *>()->count() > 0);
        what(picker, picker->findChild<PhoneScreen *>());
        if (picker->isVisible())  // what failed left it open
            picker->reject();
    });
}

static void clickPhone(PhoneScreen *screen, QPoint p)
{
    const QPoint at = screen->toWidget(QRect(p, QSize(1, 1))).center().toPoint();
    QVERIFY((screen->toPhone(at) - p).manhattanLength() < 12);
    QTest::mouseClick(screen, Qt::LeftButton, {}, at);
}

static QPushButton *okButton(ScreenPicker *p)
{
    for (QPushButton *b : p->findChildren<QPushButton *>())
        if (b->text().remove('&').compare("ok", Qt::CaseInsensitive) == 0)
            return b;
    return nullptr;
}

void WindowTest::pickElement()
{
    add("Tap text");
    inPicker([](ScreenPicker *p, PhoneScreen *s) {
        QVERIFY(!okButton(p)->isEnabled());
        clickPhone(s, {200, 880});
        QCOMPARE(p->text(), QString("Check transaction"));
        QVERIFY(p->isElement());
        okButton(p)->click();
    });
    button("PICK FROM SCREEN")->click();
    QCOMPARE(m_steps->item(0)->text(), QString("Tap \"Check transaction\""));
    // Where there is nothing with a text, the step taps the place instead.
    inPicker([](ScreenPicker *p, PhoneScreen *s) {
        clickPhone(s, {300, 1500});
        QTRY_VERIFY(okButton(p)->isEnabled());
        okButton(p)->click();
    });
    button("PICK FROM SCREEN")->click();
    QVERIFY2(m_steps->item(0)->text().startsWith("Tap at "), qPrintable(m_steps->item(0)->text()));
}

void WindowTest::pickId()
{
    add("Tap an element by ID");
    QVERIFY(m_steps->item(0)->data(StepDelegate::ProblemRole).toBool());
    inPicker([](ScreenPicker *p, PhoneScreen *s) {
        clickPhone(s, {300, 1500});  // nothing is there
        QVERIFY(!okButton(p)->isEnabled());
        clickPhone(s, {200, 880});
        QCOMPARE(p->id(), QString("1f0c9a3e"));
        okButton(p)->click();
    });
    button("PICK FROM SCREEN")->click();
    QCOMPARE(m_steps->item(0)->text(), QString("Tap the button \"Check transaction\" with ID 1f0c9a3e"));
    QVERIFY(!m_steps->item(0)->data(StepDelegate::ProblemRole).toBool());
    // One without a text that is off screen, from the list.
    inPicker([](ScreenPicker *p, PhoneScreen *) {
        auto *list = p->findChild<QListWidget *>();
        QCOMPARE(list->count(), 3);
        list->setCurrentRow(2);
        okButton(p)->click();
    });
    button("PICK FROM SCREEN")->click();
    QCOMPARE(m_steps->item(0)->text(), QString("Tap the link without a text with ID 5e5e5e5e"));
    button("UNDO")->click();
    QVERIFY(m_steps->item(0)->text().endsWith("1f0c9a3e"));
}

// With several phones, the picker says which one it shows, and can change to another.
void WindowTest::pickOtherPhone()
{
    QTRY_VERIFY(m_manager->get("FAKE2") && m_manager->get("FAKE2")->online());
    m_dialog->selectPhone("FAKE1");
    add("Tap text");
    FakePhones::clear();
    inPicker([](ScreenPicker *p, PhoneScreen *s) {
        QCOMPARE(p->serial(), QString("FAKE1"));
        auto *phones = p->findChild<PhoneChooser *>()->findChild<QComboBox *>();
        QVERIFY(phones->isVisible() && phones->count() >= 2);
        auto *list = p->findChild<QListWidget *>();
        phones->setCurrentIndex(phones->findData("FAKE2"));
        QCOMPARE(list->count(), 0);  // nothing of the other phone is left to choose
        QVERIFY(!okButton(p)->isEnabled());
        QTRY_VERIFY(list->count() > 0);
        QCOMPARE(p->serial(), QString("FAKE2"));
        clickPhone(s, {200, 880});
        QCOMPARE(p->text(), QString("Check transaction"));
        okButton(p)->click();
    });
    button("PICK FROM SCREEN")->click();
    QCOMPARE(m_steps->item(0)->text(), QString("Tap \"Check transaction\""));
    // The step is tested on the phone that it was picked on.
    FakePhones::clear();
    button("TEST THIS STEP")->click();
    QTRY_VERIFY(!FakePhones::calls("FAKE2").filter("tap ").isEmpty());
    QVERIFY(FakePhones::calls("FAKE1").filter("tap ").isEmpty());
    QTRY_VERIFY(!m_runner->isRunning("FAKE2"));
    // A phone that is busy with a loop isn't the one that it starts with.
    QString error;
    LoopStep wait = step("wait");
    wait.seconds = 20;
    QVERIFY(m_runner->start("FAKE2", loopOf({wait}), &error));
    QTRY_VERIFY(m_runner->isRunning("FAKE2"));
    inPicker([](ScreenPicker *p, PhoneScreen *) {
        QVERIFY(p->serial() != "FAKE2" && !p->serial().isEmpty());
        p->reject();
    });
    button("PICK FROM SCREEN")->click();
    m_runner->stop("FAKE2");
    QTRY_VERIFY(!m_runner->isRunning("FAKE2"));
    m_dialog->selectPhone("FAKE1");
}

void WindowTest::pickTab()
{
    m_dialog->selectPhone("FAKE1");
    add("Switch to a tab");
    QTimer::singleShot(0, this, [] {
        QWidget *dlg = nullptr;
        QTRY_VERIFY(dlg = QApplication::activeModalWidget());
        auto *list = dlg->findChild<QListWidget *>();
        QTRY_VERIFY(list->count() > 1);
        auto *phones = dlg->findChild<PhoneChooser *>()->findChild<QComboBox *>();
        phones->setCurrentIndex(phones->findData("FAKE2"));
        QCOMPARE(list->count(), 0);
        QTRY_VERIFY(list->count() > 1);
        list->setCurrentRow(1);
        static_cast<QDialog *>(dlg)->accept();
    });
    button("PICK FROM OPEN TABS")->click();
    QVERIFY2(m_steps->item(0)->text().contains("a.com/x?q=1"), qPrintable(m_steps->item(0)->text()));
    m_dialog->selectPhone("FAKE1");
}

void WindowTest::closeOpenTab()
{
    add("Close the open tab");
    QCOMPARE(m_steps->item(0)->text(), QString("Close the open tab"));
    QVERIFY(!m_steps->item(0)->data(StepDelegate::ProblemRole).toBool());
    QVERIFY(!button("PICK FROM OPEN TABS")->isVisible());
    // Changed to switching, it needs to know which one.
    for (QComboBox *c : m_dialog->findChildren<QComboBox *>())
        if (c->findData("close_tab") >= 0)
            c->setCurrentIndex(c->findData("tab"));
    QVERIFY(m_steps->item(0)->data(StepDelegate::ProblemRole).toBool());
    QVERIFY(button("PICK FROM OPEN TABS")->isVisible());
}

void WindowTest::tabId()
{
    auto field = [this](const QString &placeholder) {
        for (QLineEdit *e : m_dialog->findChildren<QLineEdit *>())
            if (e->isVisible() && e->placeholderText() == placeholder)
                return e;
        return static_cast<QLineEdit *>(nullptr);
    };
    add("Open an address");
    QVERIFY(field("optional, such as news"));
    QTest::keyClicks(field("optional, such as news"), "mail");
    QCOMPARE(m_steps->item(0)->text(), QString("Open https:// in the tab \"mail\""));
    add("Close a tab");
    QVERIFY(!field("optional, such as news"));
    for (QComboBox *c : m_dialog->findChildren<QComboBox *>())
        if (c->isVisible() && c->findData("current") >= 0)
            c->setCurrentIndex(c->findData("id"));
    QVERIFY(field("news"));
    QVERIFY(!button("PICK FROM OPEN TABS")->isVisible());
    QTest::keyClicks(field("news"), "mail");
    QCOMPARE(m_steps->item(1)->text(), QString("Close the tab with ID \"mail\""));
    add("Give the open tab an ID");
    QTest::keyClicks(field("news"), "found");
    QCOMPARE(m_steps->item(2)->text(), QString("Give the open tab the ID \"found\""));
    add("If a tab is open");
    const auto findBy = [&](const QString &how) {
        for (QComboBox *c : m_dialog->findChildren<QComboBox *>())
            if (c->isVisible() && c->findData("number") >= 0 && c->findData("id") >= 0) {
                QCOMPARE(c->findData("current"), -1);
                c->setCurrentIndex(c->findData(how));
            }
    };
    QVERIFY(field("example.com") && button("PICK FROM OPEN TABS")->isVisible());
    QTest::keyClicks(field("example.com"), "b.org");
    QCOMPARE(m_steps->item(3)->text(), QString("If a tab with \"b.org\" is open"));
    findBy("number");
    QVERIFY(!field("example.com"));
    QCOMPARE(m_steps->item(3)->text(), QString("If tab 1 is open"));
    findBy("id");
    QVERIFY(!button("PICK FROM OPEN TABS")->isVisible());
    field("news")->clear();
    QTest::keyClicks(field("news"), "found");
    QVERIFY2(m_steps->item(3)->text().contains("If the tab with ID \"found\" is open"), qPrintable(m_steps->item(3)->text()));
    m_steps->setCurrentRow(m_steps->count() - 1);
    add("If a tab is not open");
    QTest::keyClicks(field("example.com"), "b.org");
    QCOMPARE(m_steps->currentItem()->text(), QString("If a tab with \"b.org\" is not open"));
}

void WindowTest::blockPicker()
{
    // All of them add something, and the steps that LoopStep knows are all there.
    QStringList kinds;
    for (const BlockPicker::Block &b : BlockPicker::blocks()) {
        kinds << b.kind;
        if (QString(b.kind) == "pick")
            continue;
        const int before = m_steps->count();
        add(b.name);
        QVERIFY2(m_steps->count() > before, b.name);
        QVERIFY2(!m_steps->currentItem()->text().startsWith("Unknown"), b.name);
    }
    for (const QString &type : LoopStep::kTypes)
        QVERIFY2(kinds.contains(type) || type == "else" || type == "end_if", qPrintable(type));

    // Searching, and choosing with the keyboard.
    const int before = m_steps->count();
    BlockPicker *p = picker();
    auto *search = p->findChild<QLineEdit *>();
    auto names = [&p] {
        QStringList l;
        for (QListWidget *w : p->findChildren<QListWidget *>())
            if (w->objectName() == "steps")
                for (int i = 0; i < w->count(); ++i)
                    l << w->item(i)->text();
        return l;
    };
    QTest::keyClicks(search, "TAB close");
    QCOMPARE(names().mid(0, 2), QStringList({"Close a tab", "Close the open tab"}));
    QTest::keyClick(search, Qt::Key_Down);
    QTest::keyClick(search, Qt::Key_Return);
    QVERIFY(!p->isVisible());
    QCOMPARE(m_steps->count(), before + 1);
    QCOMPARE(m_steps->currentItem()->text(), QString("Close the open tab"));

    p = picker();
    search = p->findChild<QLineEdit *>();
    QTest::keyClicks(search, "nothing like this");
    QVERIFY(names().isEmpty());
    QTest::keyClick(search, Qt::Key_Return);
    QVERIFY(p->isVisible());
    QTest::keyClick(search, Qt::Key_Escape);
    QVERIFY(!p->isVisible());
    QCOMPARE(m_steps->count(), before + 1);
}

void WindowTest::fitsTheScreen()
{
    const QSize room = m_dialog->screen()->availableSize();
    QVERIFY(m_dialog->height() <= room.height());
    BlockPicker *p = picker();
    QVERIFY(p->height() < room.height() && p->width() < room.width());
    p->reject();
    auto *scroll = m_dialog->findChild<QScrollArea *>();
    for (const BlockPicker::Block &b : BlockPicker::blocks()) {  // no field is cut off
        if (QString(b.kind) == "pick")
            continue;
        add(b.name);
        QTest::qWait(1);
        QVERIFY2(scroll->widget()->width() <= scroll->viewport()->width(), b.name);
    }
    add("Wait");
    for (QComboBox *c : m_dialog->findChildren<QComboBox *>()) {
        if (!c->isVisible())
            continue;
        c->showPopup();
        QVERIFY2(c->view()->window()->height() < room.height() * 2 / 3, qPrintable(c->currentText()));
        c->hidePopup();
    }
}

void WindowTest::ifId()
{
    add("If an element ID appears");
    QCOMPARE(m_steps->count(), 3);
    m_steps->setCurrentRow(0);
    QVERIFY(m_steps->item(0)->data(StepDelegate::ProblemRole).toBool());
    inPicker([](ScreenPicker *p, PhoneScreen *s) {
        clickPhone(s, {700, 1250});
        okButton(p)->click();
    });
    button("PICK FROM SCREEN")->click();
    QCOMPARE(m_steps->count(), 3);  // still an If
    QCOMPARE(m_steps->item(0)->text(), QString("If the button without a text with ID 00aa11bb-2 is on the page"));
    QVERIFY(!m_steps->item(0)->data(StepDelegate::ProblemRole).toBool());
}

void WindowTest::pickArea()
{
    // A tap on something without a text becomes this step.
    add("Tap text");
    inPicker([](ScreenPicker *p, PhoneScreen *s) {
        clickPhone(s, {700, 1250});
        okButton(p)->click();
    });
    button("PICK FROM SCREEN")->click();
    QCOMPARE(m_steps->item(0)->text(), QString("Tap the button without a text with ID 00aa11bb-2"));
    button("UNDO")->click();
    QCOMPARE(m_steps->item(0)->text(), QString("Tap \"\""));

    add("Tap an area");
    QVERIFY(m_steps->item(1)->data(StepDelegate::ProblemRole).toBool());
    inPicker([](ScreenPicker *p, PhoneScreen *s) {
        clickPhone(s, {300, 1500});  // nothing is there
        QVERIFY(!okButton(p)->isEnabled());
        clickPhone(s, {200, 880});  // here also something with a text
        QCOMPARE(p->area(), QRect(100, 850, 880, 100));
        // A frame around anything, drawn from its lower right corner.
        const QPoint from = s->toWidget(QRect(600, 1800, 1, 1)).center().toPoint(), to = s->toWidget(QRect(200, 1500, 1, 1)).center().toPoint();
        QTest::mousePress(s, Qt::LeftButton, {}, from);
        send(s, QEvent::MouseMove, (from + to) / 2);
        send(s, QEvent::MouseMove, to);
        QTest::mouseRelease(s, Qt::LeftButton, {}, to);
        QVERIFY(p->kind().isEmpty());
        QVERIFY((p->area().topLeft() - QPoint(200, 1500)).manhattanLength() < 12);
        QVERIFY((p->area().bottomRight() - QPoint(600, 1800)).manhattanLength() < 12);
        okButton(p)->click();
    });
    button("PICK FROM SCREEN")->click();
    QVERIFY2(m_steps->item(1)->text().startsWith("Tap anywhere in the area at "), qPrintable(m_steps->item(1)->text()));
    QVERIFY(!m_steps->item(1)->data(StepDelegate::ProblemRole).toBool());
}

void WindowTest::pickPoint()
{
    add("Tap coordinates");
    inPicker([](ScreenPicker *p, PhoneScreen *s) {
        clickPhone(s, {200, 880});  // exactly there, although it is on a button
        QVERIFY((p->point() - QPoint(200, 880)).manhattanLength() < 12);
        okButton(p)->click();
    });
    button("PICK FROM SCREEN")->click();
    QVERIFY2(m_steps->item(0)->text().startsWith("Tap at "), qPrintable(m_steps->item(0)->text()));
    QVERIFY(m_steps->item(0)->text() != "Tap at 0, 0");
}

void WindowTest::pickText()
{
    add("Wait for text");
    inPicker([](ScreenPicker *p, PhoneScreen *s) {
        clickPhone(s, {300, 1500});  // there is none
        QTRY_VERIFY(p->findChildren<QLabel *>().last()->text().contains("no text"));
        QVERIFY(!okButton(p)->isEnabled());
        clickPhone(s, {1030, 900});
        QTRY_COMPARE(p->text(), QString("$25.00"));
        okButton(p)->click();
    });
    button("PICK FROM SCREEN")->click();
    QCOMPARE(m_steps->item(0)->text(), QString("Wait for \"$25.00\""));
}

void WindowTest::addByPicking()
{
    inPicker([](ScreenPicker *p, PhoneScreen *) { p->reject(); });
    add("Tap something on the screen…");
    QCOMPARE(m_steps->count(), 0);
    inPicker([](ScreenPicker *p, PhoneScreen *s) {
        clickPhone(s, {200, 880});
        okButton(p)->click();
    });
    add("Tap something on the screen…");
    QCOMPARE(m_steps->count(), 1);
    QCOMPARE(m_steps->item(0)->text(), QString("Tap \"Check transaction\""));
}

static QLineEdit *field(LoopsDialog *d, const QString &placeholder)
{
    for (QLineEdit *e : d->findChildren<QLineEdit *>())
        if (e->placeholderText() == placeholder)
            return e;
    return nullptr;
}

void WindowTest::popups()
{
    add("Swipe");
    QTest::keyClicks(field(m_dialog, "Name of the loop"), "With pop-ups");
    QTest::keyClicks(field(m_dialog, "No thanks; Close offer"), " No, thanks ;; Close");
    button("SAVE")->click();
    Loop loop;
    QString error;
    QVERIFY(LoopStore::load("With pop-ups", &loop, &error));
    QCOMPARE(loop.popups, QStringList({"No, thanks", "Close"}));
    button("NEW")->click();
    QCOMPARE(field(m_dialog, "No thanks; Close offer")->text(), QString());
    LoopStore::remove("With pop-ups");
}

void WindowTest::ifCaptcha()
{
    add("If a CAPTCHA appears");
    QStringList texts;
    for (int i = 0; i < m_steps->count(); ++i) {
        texts << m_steps->item(i)->text();
        QVERIFY(!m_steps->item(i)->data(StepDelegate::ProblemRole).toBool());
    }
    QCOMPARE(texts, QStringList({"If a CAPTCHA appears", "Wait for a person at a CAPTCHA", "Else", "End if"}));
    QTest::keyClicks(field(m_dialog, "Name of the loop"), "Asks");
    button("SAVE")->click();
    Loop loop;
    QString error;
    QVERIFY(LoopStore::load("Asks", &loop, &error));
    QCOMPARE(loop.steps[0].check, QString("captcha"));
    QCOMPARE(loop.steps[1].seconds, 300.0);
    QVERIFY(!button("CONTINUE")->isVisible());
    LoopStore::remove("Asks");
}

// The phone's box has the button only while a loop waits for a person.
void WindowTest::continueOnDashboard()
{
    auto *module = m_window->findChild<PhoneModule *>();
    QVERIFY(module);
    const auto shown = [&](const QString &text) {
        for (QPushButton *b : module->findChildren<QPushButton *>())
            if (b->text() == text && b->isVisible())
                return b;
        return static_cast<QPushButton *>(nullptr);
    };
    QVERIFY(!shown("CONTINUE") && shown("TOGGLE") && shown("CYCLE"));
    LoopStep person = step("wait_captcha");
    person.seconds = 30;
    QString error;
    QVERIFY2(m_runner->start("FAKE1", loopOf({step("open", "https://site.test/captcha"), person, step("swipe")}), &error), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(shown("CONTINUE"), 10000);
    QVERIFY(!shown("TOGGLE") && !shown("CYCLE") && shown("STOP"));
    QTest::qWait(50);  // for the layout
    QVERIFY(shown("CONTINUE")->width() >= shown("CONTINUE")->sizeHint().width());
    bool fits = false;
    for (QLabel *l : module->findChildren<QLabel *>())
        fits |= l->text().startsWith("CAPTCHA: ") && l->text().endsWith(" left") && l->heightForWidth(l->width()) <= l->height();
    QVERIFY(fits);
    shown("CONTINUE")->click();
    QTRY_VERIFY_WITH_TIMEOUT(!m_runner->isRunning("FAKE1"), 10000);
    QVERIFY(m_runner->status("FAKE1").value("ok").toBool());
    QTRY_VERIFY(!shown("CONTINUE") && shown("TOGGLE") && shown("CYCLE") && shown("LOOP"));
    FakePhones::clear();
}

// The TOUCH window, where the mouse works as a finger.
void WindowTest::liveScreen()
{
    QString error;
    QVERIFY(m_manager->openUrl("FAKE1", "https://site.test/tools", -1, &error));
    QTRY_VERIFY_WITH_TIMEOUT(m_manager->get("FAKE1")->page.foreground && m_manager->get("FAKE1")->page.title == "Checker", 10000);
    TouchDialog dlg(m_manager.get(), "FAKE1", "Fake");
    dlg.setStyleSheet(Theme::styleSheet());
    dlg.show();
    auto *screen = dlg.findChild<PhoneScreen *>();
    auto *list = dlg.findChild<QTreeWidget *>();
    QTRY_VERIFY(!screen->screenSize().isEmpty() && list->topLevelItemCount() > 0);
    const auto box = [&](const QString &text) {
        for (QCheckBox *b : dlg.findChildren<QCheckBox *>())
            if (b->text() == text)
                return b;
        qFatal("There is no box %s", qPrintable(text));
    };
    const auto button = [&](const QString &text) {
        for (QPushButton *b : dlg.findChildren<QPushButton *>())
            if (b->text() == text)
                return b;
        qFatal("There is no button %s", qPrintable(text));
    };
    const auto rate = [&] {
        for (QLabel *l : dlg.findChildren<QLabel *>())
            if (l->text().endsWith("pictures a second") || l->text() == "Paused")
                return l->text();
        return QString();
    };
    const auto idle = [&] { return button("SWIPE UP")->isEnabled(); };
    const auto place = [&](int x, int y) { return screen->toWidget(QRect(x, y, 1, 1)).center().toPoint(); };
    const auto calls = [] { return FakePhones::calls("FAKE1"); };
    QTRY_VERIFY(rate().endsWith("pictures a second"));

    // Chromium is in front, so it does the touching.
    QTRY_VERIFY(idle());
    FakePhones::clear();
    box("Mark elements")->setChecked(true);
    QTest::mouseClick(screen, Qt::LeftButton, {}, place(540, 900));
    QCOMPARE(list->currentItem()->text(0), QString("Check transaction"));
    QTRY_COMPARE(calls().size(), 1);
    QVERIFY2(calls()[0].startsWith("tap 5") && calls()[0].contains(','), qPrintable(calls()[0]));
    const QString shots = qEnvironmentVariable("ANT_SHOTS");
    if (!shots.isEmpty())
        dlg.grab().save(shots + "/touch.png");
    const auto drag = [&](QPoint from, QPoint to) {
        QTest::mousePress(screen, Qt::LeftButton, {}, from);
        QMouseEvent move(QEvent::MouseMove, to, screen->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, {});
        QApplication::sendEvent(screen, &move);
        QTest::mouseRelease(screen, Qt::LeftButton, {}, to);
    };
    drag(place(540, 1500), place(560, 700));  // while the tap still runs: it waits
    QTRY_COMPARE_WITH_TIMEOUT(calls().size(), 2, 10000);
    QVERIFY(calls()[1].startsWith("swipe"));
    QTRY_VERIFY(idle());
    drag(place(200, 900), place(900, 950));  // Chromium has no such swipe
    QTest::qWait(300);
    QCOMPARE(calls().size(), 2);

    const QPoint middle = place(540, 1200);
    QWheelEvent wheel(middle, screen->mapToGlobal(middle), {}, {0, -120}, {}, {}, Qt::NoScrollPhase, false);
    QApplication::sendEvent(screen, &wheel);
    QTRY_COMPARE(calls().size(), 3);
    QVERIFY(calls()[2].startsWith("swipe"));

    // Only watching: nothing on the picture and no key does anything.
    QSignalSpy touching(&dlg, &TouchDialog::touchingChanged);
    box("Touch with the mouse")->setChecked(false);
    QTRY_VERIFY(idle());
    QTest::qWait(1200);  // the list is read once more
    QTRY_VERIFY(idle());
    QTest::mouseClick(screen, Qt::LeftButton, {}, place(540, 900));
    drag(place(540, 1500), place(560, 700));
    QApplication::sendEvent(screen, &wheel);
    QVERIFY(!button("BACK")->isEnabled() && !button("HOME")->isEnabled() && !button("WAKE")->isEnabled());
    QTest::qWait(500);
    QCOMPARE(calls().size(), 3);
    QTRY_VERIFY(rate().endsWith("pictures a second"));
    box("Touch with the mouse")->setChecked(true);
    QVERIFY(button("BACK")->isEnabled());
    QCOMPARE(touching.size(), 2);

    // Something else is in front.
    QFile state(qEnvironmentVariable("ANT_FAKE_DIR") + "/FAKE1.state");
    QVERIFY(state.open(QIODevice::WriteOnly));
    state.write(R"({"tab": 5, "foreground": false, "url": "https://site.test/tools", "title": "Checker", "incognito": false})");
    state.close();
    QTRY_VERIFY_WITH_TIMEOUT(!m_manager->get("FAKE1")->page.foreground, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(idle(), 10000);
    FakePhones::clear();
    const QPoint point = place(300, 600);
    QTest::mouseClick(screen, Qt::LeftButton, {}, point);
    const QPoint p = screen->toPhone(point);
    QTRY_COMPARE(calls(), QStringList{QString("key tap %1 %2").arg(p.x()).arg(p.y())});
    QTRY_VERIFY(idle());
    button("WAKE")->click();
    QTRY_COMPARE(calls().last(), QString("key keyevent KEYCODE_WAKEUP"));

    // No more pictures, but it can go on.
    box("Live")->setChecked(false);
    QCOMPARE(rate(), QString("Paused"));
    QTest::qWait(300);
    QCOMPARE(rate(), QString("Paused"));
    box("Live")->setChecked(true);
    QTRY_VERIFY(rate().endsWith("pictures a second"));
    dlg.close();
    FakePhones::clear();
}

void WindowTest::liveVideo()
{
    if (!ScreenVideo::isAvailable())
        QSKIP("Ant Manager was built without video");
    QCOMPARE(ScreenVideo::videoSize({1080, 2400}), QSize(720, 1600));
    QCOMPARE(ScreenVideo::videoSize({2400, 1080}), QSize(1600, 720));
    QCOMPARE(ScreenVideo::videoSize({480, 800}), QSize(480, 800));
    TouchDialog dlg(m_manager.get(), "FAKE2", "Fake");
    dlg.setStyleSheet(Theme::styleSheet());
    dlg.show();
    auto *screen = dlg.findChild<PhoneScreen *>();
    const auto shows = [&](const QString &text) {
        for (QLabel *l : dlg.findChildren<QLabel *>())
            if (l->text().startsWith(text) && l->text().endsWith("pictures a second"))
                return true;
        return false;
    };
    const auto color = [&] { return screen->grab().toImage().pixelColor(screen->rect().center()); };
    // The phone can't send a video, so there are pictures.
    QTRY_VERIFY_WITH_TIMEOUT(!screen->screenSize().isEmpty(), 10000);
    QTRY_VERIFY(shows(""));
    QVERIFY(!shows("Video"));
    // Later it can. The last picture of it is shown too, although none comes after it.
    QFile video(qEnvironmentVariable("ANT_FAKE_DIR") + "/FAKE2.video");
    QVERIFY(video.open(QIODevice::WriteOnly));
    video.close();
    QTRY_VERIFY_WITH_TIMEOUT(shows("Video"), 20000);
    QTRY_VERIFY2_WITH_TIMEOUT(color().green() > 180 && color().red() < 60 && color().blue() < 60, qPrintable(color().name()), 5000);
    QCOMPARE(screen->screenSize(), QSize(1080, 2400));  // for touching, not that of the video
    QElapsedTimer t;
    t.start();
    dlg.close();
    QVERIFY(t.elapsed() < 1000);

    // A phone that records but sends nothing is asked again soon, without pictures in between.
    QFile silent(qEnvironmentVariable("ANT_FAKE_DIR") + "/FAKE2.silent");
    QVERIFY(silent.open(QIODevice::WriteOnly));
    silent.close();
    ScreenVideo again("FAKE2");
    QSignalSpy pictures(&again, &ScreenVideo::pictureReady), ended(&again, &ScreenVideo::ended);
    again.start();
    QTRY_VERIFY_WITH_TIMEOUT(!pictures.isEmpty(), 6000);
    QVERIFY(ended.isEmpty() && !silent.exists());
    video.remove();
}

// The SCREENS window: which phones, how many, and whether they are live and can be touched.
void WindowTest::severalScreens()
{
    // As many columns as make them the largest.
    QCOMPARE(ScreensDialog::columnsFor(1, {1000, 700}), 1);
    QCOMPARE(ScreensDialog::columnsFor(4, {1000, 700}), 4);
    QCOMPARE(ScreensDialog::columnsFor(4, {500, 1400}), 2);
    QCOMPARE(ScreensDialog::columnsFor(12, {1600, 900}), 6);

    for (const char *serial : {"FAKE1", "FAKE2", "FAKE3", "FAKE4"})
        QTRY_VERIFY_WITH_TIMEOUT(m_manager->get(serial) && m_manager->get(serial)->online(), 10000);
    const auto open = [&] {
        for (QPushButton *b : m_window->findChildren<QPushButton *>())
            if (b->text() == "SCREENS")
                b->click();
        return m_window->findChild<ScreensDialog *>();
    };
    QPointer<ScreensDialog> dlg = open();
    QVERIFY(dlg);
    const auto screens = [&] { return dlg->findChildren<LiveScreen *>(); };
    const auto box = [&](const QString &text) {
        for (QCheckBox *b : dlg->findChildren<QCheckBox *>())
            if (b->text() == text)
                return b;
        qFatal("There is no box %s", qPrintable(text));
    };
    const auto buttons = [&](const QString &text) {
        QList<QPushButton *> found;
        for (QPushButton *b : dlg->findChildren<QPushButton *>())
            if (b->text() == text && b->isVisible())
                found << b;
        return found;
    };
    const auto says = [&](const QString &text) {
        for (QLabel *l : dlg->findChildren<QLabel *>())
            if (l->isVisible() && l->text() == text)
                return true;
        return false;
    };
    const auto allShown = [&] {
        for (LiveScreen *s : screens())
            if (s->screenSize().isEmpty() || !s->isVisible())
                return false;
        return true;
    };

    // All of them, and only to watch.
    QTRY_COMPARE(screens().size(), 4);
    QTRY_VERIFY_WITH_TIMEOUT(allShown(), 15000);
    QVERIFY(says("4 phones") && buttons("NEXT").isEmpty() && buttons("BACK").isEmpty());
    const QString shots = qEnvironmentVariable("ANT_SHOTS");
    if (!shots.isEmpty())
        dlg->grab().save(shots + "/screens.png");
    FakePhones::clear();
    const auto middle = [](LiveScreen *s) { return s->toWidget(QRect(300, 600, 1, 1)).center().toPoint(); };
    QTest::mouseClick(screens()[1], Qt::LeftButton, {}, middle(screens()[1]));
    QTest::qWait(400);
    for (const char *serial : {"FAKE1", "FAKE2", "FAKE3", "FAKE4"})
        QVERIFY(FakePhones::calls(serial).isEmpty());

    // Touching reaches only the phone that was clicked.
    box("Touch with the mouse")->setChecked(true);
    QTRY_COMPARE(buttons("BACK").size(), 4);
    QTest::qWait(100);
    if (!shots.isEmpty())
        dlg->grab().save(shots + "/screens-touch.png");
    QTest::mouseClick(screens()[1], Qt::LeftButton, {}, middle(screens()[1]));
    QTRY_COMPARE(FakePhones::calls("FAKE2").size(), 1);
    QVERIFY2(FakePhones::calls("FAKE2")[0].contains("tap"), qPrintable(FakePhones::calls("FAKE2")[0]));
    for (const char *serial : {"FAKE1", "FAKE3", "FAKE4"})
        QVERIFY(FakePhones::calls(serial).isEmpty());

    // How many at once: the others are a page further.
    auto *atOnce = dlg->findChild<QSpinBox *>();
    atOnce->setValue(3);
    QCOMPARE(screens().size(), 3);
    QVERIFY(says("Phones 1 to 3 of 4") && !buttons("PREVIOUS")[0]->isEnabled());
    buttons("NEXT")[0]->click();
    QCOMPARE(screens().size(), 1);
    QVERIFY(says("Phone 4 of 4") && !buttons("NEXT")[0]->isEnabled());
    buttons("PREVIOUS")[0]->click();

    // Which ones. Those that stay are not started again.
    auto *list = dlg->findChild<QListWidget *>();
    QCOMPARE(list->count(), 4);
    LiveScreen *first = screens()[0];
    list->item(1)->setCheckState(Qt::Unchecked);
    QCOMPARE(screens().size(), 3);
    QVERIFY(screens().contains(first) && says("3 phones"));
    buttons("NONE")[0]->click();
    QVERIFY(screens().isEmpty() && says("Tick a phone on the left to see its screen."));
    list->item(2)->setCheckState(Qt::Checked);
    QCOMPARE(screens().size(), 1);

    box("Live")->setChecked(false);
    QCOMPARE(screens()[0]->speed(), QString("Paused"));
    QTest::qWait(1200);
    QVERIFY(says("Paused"));

    // The choices are kept.
    dlg->close();
    QTRY_VERIFY(!dlg);
    const Config saved = Config::load();
    QCOMPARE(saved.screens.hidden, QStringList({"FAKE1", "FAKE2", "FAKE4"}));
    QVERIFY(!saved.screens.live && saved.screens.touch && saved.screens.atOnce == 3);
    dlg = open();
    QCOMPARE(screens().size(), 1);
    QVERIFY(!box("Live")->isChecked() && box("Touch with the mouse")->isChecked());
    box("Live")->setChecked(true);
    QTRY_VERIFY_WITH_TIMEOUT(allShown(), 15000);

    // Closing with several of them running doesn't hold up the window.
    buttons("ALL")[0]->click();
    QTest::qWait(500);
    QElapsedTimer t;
    t.start();
    delete dlg;
    QVERIFY2(t.elapsed() < 1000, qPrintable(QString::number(t.elapsed())));
    FakePhones::clear();
}

void WindowTest::mainWindowFits()
{
    qInfo() << "main window, at least" << m_window->minimumSizeHint();
    const QString shots = qEnvironmentVariable("ANT_SHOTS");
    if (!shots.isEmpty())
        m_window->grab().save(shots + "/main.png");
    QVERIFY(m_window->minimumSizeHint().width() <= 1280);
}

void WindowTest::newSteps()
{
    add("Stop the loop");
    QVERIFY(!button("TEST THIS STEP")->isVisible());
    add("Wait for the battery");
    QCOMPARE(m_steps->item(1)->text(), QString("Wait until the battery has 50%"));
    add("If the battery is low");
    QCOMPARE(m_steps->item(2)->text(), QString("If the battery is below 20%"));
    for (int i = 0; i < 3; ++i)
        QVERIFY(!m_steps->item(i)->data(StepDelegate::ProblemRole).toBool());
}

void WindowTest::runHistory()
{
    QString error;
    QVERIFY(RunHistory::clear(&error));
    for (QPushButton *b : m_window->findChildren<QPushButton *>())
        if (b->text() == "RUN HISTORY")
            b->click();
    auto *dialog = m_window->findChild<RunHistoryDialog *>();
    QVERIFY(dialog);
    auto *table = dialog->findChild<QTableWidget *>();
    QCOMPARE(table->rowCount(), 0);
    QVERIFY(m_runner->start("FAKE1", loopOf({step("swipe")}, 1, "Good"), &error));
    QTRY_COMPARE_WITH_TIMEOUT(table->rowCount(), 1, 10000);  // it follows
    QTRY_VERIFY(!m_runner->isRunning("FAKE1"));
    LoopStep tap = step("tap", "Buy now");
    QVERIFY(m_runner->start("FAKE1", loopOf({tap}, 1, "Bad"), &error));
    QTRY_COMPARE_WITH_TIMEOUT(table->rowCount(), 2, 10000);
    QTRY_VERIFY(!m_runner->isRunning("FAKE1"));
    QCOMPARE(table->item(0, 1)->text(), QString("Bad"));  // the newest first
    QCOMPARE(table->item(0, 5)->text(), QString("failed"));  // Result column (after Rounds column)
    table->setCurrentCell(0, 0);
    bool picture = false;
    for (QLabel *l : dialog->findChildren<QLabel *>())
        picture = picture || !l->pixmap().isNull();
    QVERIFY(picture);
    delete dialog;
}

void WindowTest::addEqual()
{
    add("If a variable is equal to");
    QVERIFY(m_steps->currentItem()->text().contains("is equal to"));
    m_steps->setCurrentRow(m_steps->count() - 1);
    add("If a variable is not equal to");
    QVERIFY(m_steps->currentItem()->text().contains("is not equal to"));
    QCOMPARE(m_steps->count(), 6);
}

void WindowTest::rerunHasNoTest()
{
    addExample();
    m_steps->setCurrentRow(0);
    QVERIFY(button("TEST THIS STEP")->isVisible());
    m_steps->setCurrentRow(7);
    QVERIFY(!button("TEST THIS STEP")->isVisible());
}

// The list shows how each step of a running loop went.
void WindowTest::marks()
{
    m_names->setCurrentItem(m_names->findItems("Checker", Qt::MatchExactly).value(0));
    QCOMPARE(m_steps->count(), 7);
    auto state = [&](int row) { return m_steps->item(row)->data(StepDelegate::StateRole).toInt(); };
    QCOMPARE(state(0), int(StepDelegate::Idle));
    button("START")->click();
    QTRY_COMPARE_WITH_TIMEOUT(state(0), int(StepDelegate::Running), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(state(5), int(StepDelegate::Done), 20000);
    QCOMPARE(state(0), int(StepDelegate::Done));
    QCOMPARE(state(2), int(StepDelegate::No));
    QVERIFY(state(3) != StepDelegate::Done);
}

static QComboBox *innerBox(LoopsDialog *d)
{
    for (QComboBox *c : d->findChildren<QComboBox *>())
        if (c->itemText(0) == "Choose a loop")
            return c;
    return nullptr;
}

void WindowTest::anotherLoop()
{
    QString error;
    QVERIFY(LoopStore::save(loopOf({step("swipe")}, 0, "Forever"), &error));
    add("Run another loop");
    QVERIFY(m_steps->item(0)->data(StepDelegate::ProblemRole).toBool());  // none is chosen
    QComboBox *box = innerBox(m_dialog);
    QVERIFY(box && box->isVisible());
    QVERIFY(box->findData("Checker") > 0);
    box->setCurrentIndex(box->findData("Checker"));
    QCOMPARE(m_steps->item(0)->text(), QString("Run the loop \"Checker\""));
    QVERIFY(!m_steps->item(0)->data(StepDelegate::ProblemRole).toBool());
    box->setCurrentIndex(box->findData("Forever"));
    QVERIFY(m_steps->item(0)->data(StepDelegate::ProblemRole).toBool());
    QVERIFY(m_steps->item(0)->toolTip().contains("until it is stopped"));
    LoopStore::remove("Forever");
}

// Loops that run the renamed one still find it.
void WindowTest::renamedInOthers()
{
    QString error;
    QVERIFY(LoopStore::save(loopOf({step("swipe")}, 1, "Old name"), &error));
    QVERIFY(LoopStore::save(loopOf({step("swipe"), step("loop", "Old name")}, 1, "User"), &error));
    m_dialog->close();
    delete m_dialog;
    init();  // reads the names
    m_names->setCurrentItem(m_names->findItems("Old name", Qt::MatchExactly).value(0));
    for (QLineEdit *e : m_dialog->findChildren<QLineEdit *>())
        if (e->text() == "Old name") {
            e->setText("New name");
            emit e->textEdited(e->text());
        }
    button("SAVE")->click();
    QVERIFY(!LoopStore::names().contains("Old name") && LoopStore::names().contains("New name"));
    QCOMPARE(LoopStore::runBy("New name"), QStringList("User"));
    LoopStore::remove("New name");
    LoopStore::remove("User");
}
