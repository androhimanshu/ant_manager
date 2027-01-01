#include "LoopsDialog.h"

#include "BlockPicker.h"
#include "../DeviceManager.h"
#include "../LoopRunner.h"
#include "../Schedule.h"
#include "PhoneChooser.h"
#include "ScreenPicker.h"
#include "SoundPicker.h"
#include "StepDelegate.h"
#include "StepList.h"
#include "Theme.h"
#include "Widgets.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QEasingCurve>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QVariantAnimation>
#include <QScreen>
#include <QScrollArea>
#include <QSaveFile>
#include <QSet>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QShortcut>
#include <QSpinBox>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

using namespace Theme;

static constexpr int kCaptchaSeconds = 300;  // how long a new step waits for a person
static constexpr int kMaxUndo = 200;
static constexpr int kTypingMs = 1500;  // changes of one field without a longer break are one

static QPushButton *button(const QString &text, const QString &tip)
{
    auto *b = new QPushButton(text);
    b->setToolTip(tip);
    b->setAutoDefault(false);
    return b;
}

LoopsDialog::LoopsDialog(DeviceManager *manager, LoopRunner *runner, QWidget *parent)
    : QDialog(parent), m_manager(manager), m_runner(runner)
{
    setWindowTitle("Loops");
    const QSize room = screen()->availableSize();
    resize(qMin(1240, room.width() - 40), qMin(800, room.height() - 60));
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(16, 16, 16, 16);
    lay->setSpacing(12);
    auto *row = new QHBoxLayout;
    row->setSpacing(16);
    // Only the steps grow, so that the columns stay put when the form changes.
    QWidget *loops = buildLoops(), *steps = buildSteps(), *form = buildStepForm();
    loops->setFixedWidth(190);
    // It scrolls if the window is too low for all the fields.
    auto *scroll = new QScrollArea;
    scroll->setWidget(form);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFixedWidth(300);
    form->setObjectName("rack");
    for (QComboBox *c : form->findChildren<QComboBox *>())
        c->setMinimumWidth(80);  // or the longest entry makes the form wider than its column
    row->addWidget(loops);
    row->addWidget(steps, 1);
    row->addWidget(scroll);
    lay->addLayout(row, 1);
    lay->addWidget(buildRunBar());

    m_clock = new QTimer(this);  // for the running times
    m_clock->setInterval(500);
    connect(m_clock, &QTimer::timeout, this, &LoopsDialog::updateRun);
    connect(m_runner, &LoopRunner::changed, this, &LoopsDialog::updateRun);
    for (QComboBox *c : findChildren<QComboBox *>())
        c->setItemDelegate(new QStyledItemDelegate(c));  // or the style sheet can't give the rows more room
    // The text fields have an undo of their own, which would stop at the field.
    for (QLineEdit *e : findChildren<QLineEdit *>())
        e->installEventFilter(this);
    connect(new QShortcut(QKeySequence::Undo, this), &QShortcut::activated, m_undoButton, &QPushButton::click);
    connect(new QShortcut(QKeySequence::Redo, this), &QShortcut::activated, m_redoButton, &QPushButton::click);
    setDevices(m_manager->snapshot());
    const QStringList names = LoopStore::names();
    reloadNames(names.value(0));
    if (names.isEmpty())
        newLoop();
}

// ------------------------------------------------------------------ layout
QWidget *LoopsDialog::buildLoops()
{
    auto *w = new QWidget;
    auto *lay = new QVBoxLayout(w);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->addWidget(makeLegend("Loops", 10, LegendDim));
    m_names = new QListWidget;
    m_names->setObjectName("loops");
    m_names->setIconSize({14, 14});
    m_names->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_names->setTextElideMode(Qt::ElideRight);
    connect(m_names, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item, QListWidgetItem *before) {
        if (!item || item->text() == m_savedName)
            return;
        if (!askToSave()) {
            const QSignalBlocker b(m_names);
            m_names->setCurrentItem(before);
            return;
        }
        Loop loop;
        QString error;
        if (LoopStore::load(item->text(), &loop, &error)) {
            showLoop(loop);
            message({}, true);
        } else {
            message(error, false);
        }
    });
    lay->addWidget(m_names, 1);
    auto *row = new QHBoxLayout;
    auto *add = button("NEW", "Start a new loop");
    connect(add, &QPushButton::clicked, this, [this] {
        if (askToSave())
            newLoop();
    });
    m_delete = button("DELETE", "Delete this loop");
    connect(m_delete, &QPushButton::clicked, this, &LoopsDialog::deleteLoop);
    row->addWidget(add);
    row->addWidget(m_delete);
    lay->addLayout(row);
    auto *files = new QHBoxLayout;
    auto *import = button("IMPORT", "Add loops from a file. Loops that you have are never replaced.");
    connect(import, &QPushButton::clicked, this, &LoopsDialog::importLoops);
    m_export = button("EXPORT", "Save loops to a file, as a backup or for another computer");
    m_export->setObjectName("menu");
    auto *menu = new QMenu(m_export);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        menu->clear();
        auto *one = menu->addAction("This loop", this, [this] { exportLoops({m_savedName}); });
        one->setEnabled(!m_savedName.isEmpty());
        menu->addAction("All loops", this, [this] { exportLoops(LoopStore::names()); })->setEnabled(m_names->count() > 0);
    });
    m_export->setMenu(menu);
    files->addWidget(import);
    files->addWidget(m_export);
    lay->addLayout(files);
    return w;
}

QWidget *LoopsDialog::buildSteps()
{
    auto *w = new QWidget;
    auto *lay = new QVBoxLayout(w);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->addWidget(makeLegend("Steps", 10, LegendDim));
    auto *top = new QHBoxLayout;
    m_name = new QLineEdit;
    m_name->setPlaceholderText("Name of the loop");
    m_name->setMaxLength(60);
    connect(m_name, &QLineEdit::textEdited, this, [this] { setDirty(true); });
    m_save = button("SAVE", "Save this loop");
    connect(m_save, &QPushButton::clicked, this, &LoopsDialog::save);
    m_undoButton = button("UNDO", "Undo the last change of this loop (Ctrl+Z)");
    m_redoButton = button("REDO", "Do it again (Ctrl+Shift+Z)");
    connect(m_undoButton, &QPushButton::clicked, this, [this] { goBack(&m_undo, &m_redo); });
    connect(m_redoButton, &QPushButton::clicked, this, [this] { goBack(&m_redo, &m_undo); });
    top->addWidget(m_name, 1);
    top->addWidget(m_undoButton);
    top->addWidget(m_redoButton);
    top->addWidget(m_save);
    lay->addLayout(top);

    auto *repeat = new QHBoxLayout;
    repeat->addWidget(new QLabel("Rounds"));
    m_rounds = new QSpinBox;
    m_rounds->setRange(1, Loop::kMaxRounds);
    repeat->addWidget(m_rounds);
    m_forever = new QCheckBox("Until I stop it");
    repeat->addSpacing(8);
    repeat->addWidget(m_forever);
    repeat->addSpacing(16);
    repeat->addStretch();
    repeat->addWidget(new QLabel("Pause between"));
    m_pause = new QDoubleSpinBox;
    m_pause->setRange(0, 3600);
    m_pause->setDecimals(1);
    m_pause->setSuffix(" s");
    repeat->addWidget(m_pause);
    lay->addLayout(repeat);
    auto *close = new QHBoxLayout;
    close->addWidget(new QLabel("Close pop-ups"));
    m_popups = new QLineEdit;
    m_popups->setPlaceholderText("No thanks; Close offer");
    m_popups->setToolTip("The exact text of buttons that are tapped whenever they show up while this loop runs.\n"
                         "Separate several with semicolons.");
    connect(m_popups, &QLineEdit::textEdited, this, [this] { setDirty(true); });
    close->addWidget(m_popups, 1);
    lay->addLayout(close);
    connect(m_rounds, &QSpinBox::valueChanged, this, [this] { setDirty(true); });
    connect(m_pause, &QDoubleSpinBox::valueChanged, this, [this] { setDirty(true); });
    connect(m_forever, &QCheckBox::toggled, this, [this](bool on) {
        m_rounds->setEnabled(!on);
        setDirty(true);
    });

    auto *list = new StepList;
    list->movedWith = [this](const QList<int> &rows) { return movedWith(rows); };
    list->onMove = [this](const QList<int> &rows, int row, int to) { moveSteps(rows, row, to); };
    m_steps = list;
    m_steps->setObjectName("steps");
    m_steps->setItemDelegate(new StepDelegate(m_steps));
    m_steps->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_empty = new QLabel("<b>No steps yet.</b><br><br>"
                         "Press <b>ADD STEP</b> or <b>Insert</b> to choose the first one.");
    m_empty->setAlignment(Qt::AlignCenter);
    m_empty->setWordWrap(true);
    m_empty->setStyleSheet("color: " + LegendDim + "; font-size: 12px; padding: 24px; "
                           "border: 2px dashed " + PanelLo + "; border-radius: 8px; "
                           "background: rgba(0,0,0,40);");
    m_empty->setAttribute(Qt::WA_TransparentForMouseEvents);
    (new QVBoxLayout(m_steps->viewport()))->addWidget(m_empty);
    connect(m_steps, &QListWidget::currentRowChanged, this, [this] { showStep(); });
    connect(m_steps, &QListWidget::itemSelectionChanged, this, &LoopsDialog::selectionChanged);
    lay->addWidget(m_steps, 1);

    auto *row = new QHBoxLayout;
    auto *add = button("ADD STEP", "Add a step below the selected one (Insert)");
    add->setObjectName("add");
    connect(add, &QPushButton::clicked, this, [this] {
        auto *picker = new BlockPicker(this);
        picker->setAttribute(Qt::WA_DeleteOnClose);
        connect(picker, &BlockPicker::chosen, this, &LoopsDialog::addBlock);
        picker->open();
    });
    connect(new QShortcut(Qt::Key_Insert, m_steps, nullptr, nullptr, Qt::WidgetShortcut), &QShortcut::activated, add, &QPushButton::click);
    m_duplicate = button("DUPLICATE", "Add a copy of the selected steps below (Ctrl+D). An If is copied with everything in it.");
    m_up = button("UP", "Move the selected steps up (Alt+Up)");
    m_down = button("DOWN", "Move the selected steps down (Alt+Down)");
    m_remove = button("REMOVE", "Remove the step");
    connect(m_duplicate, &QPushButton::clicked, this, &LoopsDialog::duplicateStep);
    const std::pair<QKeySequence, QPushButton *> keys[] = {
        {Qt::CTRL | Qt::Key_D, m_duplicate}, {Qt::ALT | Qt::Key_Up, m_up}, {Qt::ALT | Qt::Key_Down, m_down}};
    for (const auto &[key, b] : keys)
        connect(new QShortcut(key, m_steps, nullptr, nullptr, Qt::WidgetShortcut), &QShortcut::activated, b, &QPushButton::click);
    connect(m_up, &QPushButton::clicked, this, [this] { moveStep(-1); });
    connect(m_down, &QPushButton::clicked, this, [this] { moveStep(1); });
    connect(m_remove, &QPushButton::clicked, this, &LoopsDialog::removeStep);
    m_drag = new QCheckBox("Drag steps");
    m_drag->setToolTip("Rearrange the selected steps by dragging them. Without this, a click only selects a step,\n"
                       "and UP and DOWN still move it. Ctrl+click or Shift+click selects several steps.");
    m_drag->setChecked(true);
    connect(m_drag, &QCheckBox::toggled, this, [this, list](bool on) {
        list->setCanDrag(on);
        emit dragStepsChanged(on);
    });
    row->addWidget(add);
    row->addSpacing(8);
    row->addWidget(m_drag);
    row->addStretch();
    for (QPushButton *b : {m_duplicate, m_up, m_down, m_remove})
        row->addWidget(b);
    lay->addLayout(row);
    return w;
}

void LoopsDialog::setDragSteps(bool on) { m_drag->setChecked(on); }

QWidget *LoopsDialog::buildStepForm()
{
    auto *w = new QWidget;
    auto *lay = new QVBoxLayout(w);
    lay->setContentsMargins(0, 0, 0, 0);
    m_selected = makeLegend("Selected step", 10, LegendDim);
    lay->addWidget(m_selected);
    m_form = new QFormLayout;
    m_form->setSpacing(10);
    m_form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_label = new QLineEdit;
    m_label->setMaxLength(LoopStep::kMaxLabel);
    m_label->setToolTip("A name of your own for this step (F2). Leave it empty for the default name.");
    m_type = new QComboBox;
    for (const BlockPicker::Block &b : BlockPicker::blocks())
        if (LoopStep::kTypes.contains(b.kind) && b.group != BlockPicker::If)
            m_type->addItem(b.name, b.kind);
    m_type->setMaxVisibleItems(12);
    m_check = new QComboBox;
    const std::pair<const char *, const char *> checks[] = {
        {"The site is in the list", "site"},
        {"The site is not in the list", "not_site"},
        {"The address has", "page"},
        {"The address doesn't have", "not_page"},
        {"The title has", "title"},
        {"The page shows", "text"},
        {"The page doesn't show", "not_text"},
        {"An element ID is on the page", "element"},
        {"An element ID isn't on the page", "not_element"},
        {"Chromium is in front", "front"},
        {"The step before failed", "failed"},
        {"The round is", "round"},
        {"The time is", "time"},
        {"A command succeeds", "command"},
        {"A variable", "variable"},
        {"The battery is below", "battery"},
        {"A CAPTCHA appears", "captcha"},
        {"A tab is open", "tab"},
        {"A tab isn't open", "not_tab"},
    };
    for (const auto &[name, check] : checks)
        m_check->addItem(name, check);
    m_check->setMaxVisibleItems(12);
    m_variable = new QLineEdit;
    m_variable->setMaxLength(30);
    m_variable->setPlaceholderText("count");
    m_from = new QComboBox;
    m_from->addItem("This text", "text");
    m_from->addItem("Its value plus a number", "add");
    m_from->addItem("The next of a list", "list");
    m_from->addItem("The output of a command", "command");
    m_from->addItem("What the page shows", "page");
    m_tabBy = new QComboBox;
    m_tabBy->addItem("Address or title", "text");
    m_tabBy->addItem("Its number", "number");
    m_tabBy->addItem("The ID you gave it", "id");
    m_tabId = new QLineEdit;
    m_tabId->setMaxLength(LoopStep::kMaxTabId);
    m_tabId->setPlaceholderText("optional, such as news");
    m_tabId->setToolTip("Opens the address in a tab of its own, which other steps can switch to or close with this ID");
    m_compare = new QComboBox;
    const std::pair<const char *, const char *> comparisons[] = {
        {"is equal to", "is"}, {"is not equal to", "not"}, {"is less than", "less"}, {"is more than", "more"},
        {"is at most", "most"}, {"is at least", "least"}, {"has", "has"},           {"doesn't have", "not_has"},
    };
    for (const auto &[name, how] : comparisons)
        m_compare->addItem(name, how);
    m_text = new QLineEdit;
    m_id = new QLineEdit;
    m_id->setPlaceholderText("1f0c9a3e");
    m_id->setToolTip("What Chromium calls the element. PICK FROM SCREEN fills it in.");
    m_index = new QSpinBox;
    m_index->setRange(1, 1000);
    m_index->setToolTip("If several things on the page have this text: which one");
    m_x = new QSpinBox;
    m_y = new QSpinBox;
    m_width = new QSpinBox;
    m_height = new QSpinBox;
    for (QSpinBox *s : {m_x, m_y, m_width, m_height})
        s->setRange(0, 10000);
    m_direction = new QComboBox;
    m_direction->addItem("Up, further down the page", "up");
    m_direction->addItem("Down, further up the page", "down");
    m_count = new QSpinBox;
    m_count->setRange(1, 100);
    m_key = new QComboBox;
    m_key->addItem("Back", "back");
    m_key->addItem("Enter", "enter");
    m_seconds = new QDoubleSpinBox;
    m_seconds->setRange(0, 3600);
    m_seconds->setDecimals(1);
    m_seconds->setSuffix(" s");
    m_onFail = new QComboBox;
    m_onFail->addItem("Stop the loop", "stop");
    m_onFail->addItem("Try twice more, then stop", "retry");
    m_onFail->addItem("Skip the step", "skip");
    m_form->addRow("Name", m_label);
    m_form->addRow("Do", m_type);
    m_form->addRow("If", m_check);
    m_form->addRow("Variable", m_variable);
    m_form->addRow("Set to", m_from);
    m_form->addRow("Condition", m_compare);
    m_form->addRow("Find by", m_tabBy);
    m_form->addRow("Text", m_text);
    m_form->addRow("Tab ID", m_tabId);
    m_form->addRow("ID", m_id);
    m_inner = new QComboBox;
    m_inner->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_inner->setToolTip("It runs on the same phone, with its own number of rounds. The next step starts when it has finished.");
    m_form->addRow("Loop", m_inner);
    m_sound = new SoundPicker(false);
    m_form->addRow("Sound", m_sound);
    m_form->addRow("Match", m_index);
    m_form->addRow("X", m_x);
    m_form->addRow("Y", m_y);
    m_form->addRow("Width", m_width);
    m_form->addRow("Height", m_height);
    m_form->addRow("Direction", m_direction);
    m_form->addRow("Times", m_count);
    m_form->addRow("Key", m_key);
    m_form->addRow("Time", m_seconds);
    m_form->addRow("If it fails", m_onFail);
    lay->addLayout(m_form);

    for (QComboBox *c : {m_type, m_check, m_from, m_tabBy})  // they decide which fields there are
        connect(c, &QComboBox::currentIndexChanged, this, [this] {
            if (m_loading)
                return;
            readStep();
            showStep();
        });
    connect(m_text, &QLineEdit::textEdited, this, &LoopsDialog::readStep);
    connect(m_label, &QLineEdit::textEdited, this, &LoopsDialog::readStep);
    connect(m_tabId, &QLineEdit::textEdited, this, &LoopsDialog::readStep);
    connect(new QShortcut(Qt::Key_F2, this), &QShortcut::activated, this, [this] {
        if (m_label->isVisible()) {
            m_label->setFocus();
            m_label->selectAll();
        }
    });
    connect(m_id, &QLineEdit::textEdited, this, &LoopsDialog::readStep);
    connect(m_variable, &QLineEdit::textEdited, this, &LoopsDialog::readStep);
    connect(m_sound, &SoundPicker::changed, this, &LoopsDialog::readStep);
    for (QSpinBox *s : {m_index, m_x, m_y, m_width, m_height, m_count})
        connect(s, &QSpinBox::valueChanged, this, &LoopsDialog::readStep);
    connect(m_seconds, &QDoubleSpinBox::valueChanged, this, &LoopsDialog::readStep);
    for (QComboBox *c : {m_compare, m_direction, m_key, m_onFail, m_inner})
        connect(c, &QComboBox::currentIndexChanged, this, &LoopsDialog::readStep);

    m_insert = button("INSERT VARIABLE", "Use the value of a variable in this text");
    m_insert->setObjectName("menu");
    auto *variables = new QMenu(m_insert);
    connect(variables, &QMenu::aboutToShow, this, &LoopsDialog::fillVariableMenu);
    m_insert->setMenu(variables);
    m_pick = button("PICK FROM SCREEN", "Choose from what the phone shows now");
    connect(m_pick, &QPushButton::clicked, this, &LoopsDialog::pick);
    m_test = button("TEST THIS STEP", "Run only this step, once, on the phone below");
    connect(m_test, &QPushButton::clicked, this, [this] {
        const int row = m_steps->currentRow();
        if (row < 0)
            return;
        Loop one;
        one.name = "test of step " + QString::number(row + 1);
        one.steps = {m_loop.steps[row]};
        one.popups = popups();
        if (one.steps[0].type == "if") {
            LoopStep end;
            end.type = "end_if";
            one.steps << end;
        }
        m_testRow = row;
        m_testSerial = phone();
        // The other steps don't run, so use the values of the last run.
        const Variables::Map last = m_runner->variables(phone());
        Variables::Map start;
        for (const QString &v : variableNames())
            start[v] = last.value(v);
        run(one, start, true);
    });
    lay->addSpacing(6);
    lay->addWidget(m_insert);
    lay->addWidget(m_pick);
    lay->addWidget(m_test);
    lay->addStretch();
    return w;
}

QWidget *LoopsDialog::buildRunBar()
{
    auto *w = new QFrame;
    w->setObjectName("card");
    auto *lay = new QVBoxLayout(w);
    lay->setContentsMargins(14, 12, 14, 12);
    lay->setSpacing(10);

    auto *head = new QHBoxLayout;
    head->setSpacing(12);
    m_state = new QLabel;
    m_state->setAlignment(Qt::AlignCenter);
    m_state->setFont(legendFont(10, true, 1));
    m_state->setFixedSize(92, 22);
    m_doing = new QLabel;
    m_doing->setTextFormat(Qt::PlainText);
    m_doing->setWordWrap(true);
    m_doing->setFixedHeight(34);  // two lines, so that nothing jumps
    m_doing->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_info = new QLabel;
    m_info->setFont(monoFont(12));
    head->addWidget(m_state);
    head->addWidget(m_doing, 1);
    head->addWidget(m_info);
    lay->addLayout(head);
    m_progress = new QProgressBar;
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(6);
    lay->addWidget(m_progress);
    m_values = new QLabel;  // of the variables, if there are any
    m_values->setTextFormat(Qt::PlainText);
    m_values->setMinimumWidth(1);  // cut off instead of widening the window
    m_values->setVisible(false);
    lay->addWidget(m_values);

    auto *row = new QHBoxLayout;
    row->setSpacing(10);
    row->addWidget(new QLabel("Phone"));
    m_phone = new QComboBox;
    m_phone->setMinimumWidth(220);
    connect(m_phone, &QComboBox::currentIndexChanged, this, &LoopsDialog::updateRun);
    row->addWidget(m_phone);
    m_message = new QLabel;
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::PlainText);
    row->addWidget(m_message, 1);
    m_start = button("START", "Save this loop and run it on the phone");
    m_start->setObjectName("start");
    connect(m_start, &QPushButton::clicked, this, [this] {
        if (save()) {
            m_testRow = -1;
            run(m_loop);
        }
    });
    m_stop = button("STOP", "Stop after the current step");
    m_stop->setObjectName("stop");
    connect(m_stop, &QPushButton::clicked, this, [this] { m_runner->stop(phone()); });
    m_continue = new GlowButton("CONTINUE");
    m_continue->setToolTip("You have completed the CAPTCHA on the phone. The loop usually notices by itself.");
    m_continue->setVisible(false);
    connect(m_continue, &QPushButton::clicked, this, [this] { m_runner->personIsDone(phone()); });
    row->addWidget(m_continue);
    row->addWidget(m_start);
    row->addWidget(m_stop);
    lay->addLayout(row);
    return w;
}

// ------------------------------------------------------------------- loops
void LoopsDialog::reloadNames(const QString &select)
{
    {
        const QSignalBlocker b(m_names);
        m_names->clear();
        m_names->addItems(LoopStore::names());
        m_names->setCurrentRow(-1);
    }
    for (int i = 0; i < m_names->count(); ++i)
        if (m_names->item(i)->text() == select)
            m_names->setCurrentRow(i);
}

void LoopsDialog::showLoop(const Loop &loop)
{
    m_loop = loop;
    m_savedName = loop.name;
    m_loading = true;
    m_name->setText(loop.name);
    m_forever->setChecked(loop.rounds == 0);
    m_rounds->setEnabled(loop.rounds != 0);
    m_rounds->setValue(qMax(1, loop.rounds));
    m_pause->setValue(loop.pause);
    m_popups->setText(loop.popups.join("; "));
    m_loading = false;
    refreshStepList();
    selectStep(loop.steps.isEmpty() ? -1 : 0);
    setDirty(false);
    forgetChanges();
}

void LoopsDialog::newLoop()
{
    {
        const QSignalBlocker b(m_names);
        m_names->setCurrentRow(-1);
        m_names->clearSelection();
    }
    showLoop({});
    message("Give the loop a name and add its steps. Typed text is saved unencrypted, so don't use passwords.", true);
    m_name->setFocus();
}

QStringList LoopsDialog::popups() const
{
    QStringList list;
    for (const QString &s : m_popups->text().split(';'))
        if (!s.trimmed().isEmpty())
            list << s.trimmed();
    return list;
}

void LoopsDialog::exportLoops(const QStringList &names)
{
    if (!askToSave())
        return;
    QString error;
    const QByteArray data = LoopStore::toFile(names, &error);
    if (data.isEmpty())
        return message("Not exported: " + error, false);
    static const QRegularExpression unsafe("[^\\w ().-]", QRegularExpression::UseUnicodePropertiesOption);
    const QString name = names.size() == 1 ? QString(names[0]).replace(unsafe, "_") : "Ant Manager loops " + QDate::currentDate().toString(Qt::ISODate);
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString path = QFileDialog::getSaveFileName(this, "Export loops", folder + '/' + name + ".json", "Loops (*.json)");
    if (path.isEmpty())
        return;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit())
        return message("Not exported: " + f.errorString(), false);
    message("Exported. The file has everything in the steps, also typed text and commands.", true);
}

void LoopsDialog::importLoops()
{
    if (!askToSave())
        return;
    const QString path = QFileDialog::getOpenFileName(this, "Import loops",
                                                      QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation), "Loops (*.json)");
    if (path.isEmpty())
        return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return message("Not imported: " + f.errorString(), false);
    LoopStore::Imported in;
    QString error;
    if (f.size() > 20 << 20 || !LoopStore::fromFile(f.readAll(), &in, &error))
        return message("Not imported: " + (error.isEmpty() ? QString("the file is too big") : error), false);
    m_savedName.clear();  // so that the list shows the new one
    reloadNames(in.added.isEmpty() ? in.same.value(0) : in.added[0]);
    QString text = in.added.isEmpty() ? QString("You have these loops already.")
                                      : QString("Added %1 loop%2.").arg(in.added.size()).arg(in.added.size() == 1 ? "" : "s");
    if (!in.renamed.isEmpty())
        text += QString(" %1 got a new name, as you have another loop with the old one.").arg(in.renamed.size());
    if (in.commands)
        text += QString(" They run commands on this computer in %1 step%2. Read those before you start a loop.")
                    .arg(in.commands).arg(in.commands == 1 ? "" : "s");
    message(text, in.commands == 0);
}

void LoopsDialog::deleteLoop()
{
    if (m_savedName.isEmpty())
        return newLoop();
    const QStringList users = LoopStore::runBy(m_savedName);
    if (QMessageBox::question(this, "Delete loop",
                              QString("Delete the loop \"%1\"? This can't be undone.").arg(m_savedName)
                                  + (users.isEmpty() ? QString() : "\n\nIt is run by " + users.join(", ") + ", which won't work without it.")
                                  + (ScheduleStore::uses(m_savedName) ? "\n\nThe schedule starts it, which won't work without it." : ""))
        != QMessageBox::Yes)
        return;
    LoopStore::remove(m_savedName);
    setDirty(false);
    m_savedName.clear();
    const QStringList names = LoopStore::names();
    reloadNames(names.value(0));
    if (names.isEmpty())
        newLoop();
}

bool LoopsDialog::save()
{
    m_loop.name = m_name->text().trimmed();
    m_loop.rounds = m_forever->isChecked() ? 0 : m_rounds->value();
    m_loop.pause = m_pause->value();
    m_loop.popups = popups();
    QString error = LoopStore::nameProblem(m_loop.name);
    if (error.isEmpty())
        error = m_loop.stepsProblem();
    if (error.isEmpty() && m_loop.name != m_savedName && LoopStore::names().contains(m_loop.name)
        && QMessageBox::question(this, "Replace loop",
                                 QString("There already is a loop \"%1\". Replace it?").arg(m_loop.name))
               != QMessageBox::Yes)
        return false;
    if (!error.isEmpty() || !LoopStore::save(m_loop, &error)) {
        message("Not saved: " + error, false);
        return false;
    }
    QStringList updated;
    if (!m_savedName.isEmpty() && m_savedName != m_loop.name) {  // it was renamed
        for (const QString &name : LoopStore::runBy(m_savedName)) {
            Loop other;
            QString ignored;
            if (name == m_savedName || !LoopStore::load(name, &other, &ignored))
                continue;
            for (LoopStep &s : other.steps)
                if (s.type == "loop" && s.text == m_savedName)
                    s.text = m_loop.name;
            if (LoopStore::save(other, &ignored))
                updated << name;
        }
        ScheduleStore::renameLoop(m_savedName, m_loop.name);
        LoopStore::remove(m_savedName);
    }
    m_savedName = m_loop.name;
    setDirty(false);
    reloadNames(m_savedName);
    // It can still be of use to a loop that runs it, and sets the variables that it lacks.
    const QString problem = LoopStore::problem(m_loop);
    if (!problem.isEmpty())
        message("Saved, but it can't run on its own: " + problem, false);
    else
        message(updated.isEmpty() ? QString("Saved.") : "Saved, and renamed in " + updated.join(", ") + ".", true);
    return true;
}

bool LoopsDialog::askToSave()
{
    if (!m_dirty)
        return true;
    const auto answer = QMessageBox::question(this, "Unsaved changes", "Save the changes to this loop?",
                                              QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Save)
        return save();
    if (answer == QMessageBox::Discard)
        setDirty(false);
    return answer == QMessageBox::Discard;
}

void LoopsDialog::setDirty(bool dirty)
{
    if (m_loading)
        return;
    if (dirty) {
        remember();
        dirty = now().loop.toJson() != m_saved;  // not after undoing everything
    } else {
        m_saved = now().loop.toJson();
    }
    m_dirty = dirty;
    m_save->setEnabled(dirty);
    m_delete->setEnabled(!m_savedName.isEmpty());
}

LoopsDialog::State LoopsDialog::now() const
{
    State s{m_loop, m_steps->currentRow()};
    s.loop.name = m_name->text().trimmed();
    s.loop.rounds = m_forever->isChecked() ? 0 : m_rounds->value();
    s.loop.pause = m_pause->value();
    s.loop.popups = popups();
    return s;
}

void LoopsDialog::remember()
{
    const State s = now();
    if (s.loop.toJson() == m_last.loop.toJson())
        return;
    // Typing changes the loop with every letter. That is one change, as long as
    // it goes on in the same field of the same step.
    int changed = -1;  // the name, rounds or pause
    if (s.loop.steps.size() != m_last.loop.steps.size()) {
        changed = -2;  // steps were added or removed
    } else {
        for (int i = 0, n = 0; i < s.loop.steps.size(); ++i)
            if (s.loop.steps[i].toJson() != m_last.loop.steps[i].toJson())
                changed = ++n == 1 ? i : -2;  // a step, or several that were moved
    }
    const QWidget *field = QApplication::focusWidget();
    const bool typing = changed != -2 && changed == m_changed && field == m_changedIn && m_sinceChange.isValid()
                        && m_sinceChange.elapsed() < kTypingMs && !m_undo.isEmpty();
    if (!typing) {
        m_undo << m_last;
        if (m_undo.size() > kMaxUndo)
            m_undo.removeFirst();
    }
    m_changed = changed;
    m_changedIn = field;
    m_sinceChange.start();
    m_redo.clear();
    m_last = s;
    m_undoButton->setEnabled(true);
    m_redoButton->setEnabled(false);
}

void LoopsDialog::goBack(QList<State> *from, QList<State> *to)
{
    if (from->isEmpty())
        return;
    State current = now();
    const State s = from->takeLast();
    *to << current;
    m_loop = s.loop;
    m_loading = true;
    if (m_name->text().trimmed() != s.loop.name)
        m_name->setText(s.loop.name);
    m_forever->setChecked(s.loop.rounds == 0);
    m_rounds->setEnabled(s.loop.rounds != 0);
    if (s.loop.rounds)
        m_rounds->setValue(s.loop.rounds);
    m_pause->setValue(s.loop.pause);
    if (popups() != s.loop.popups)
        m_popups->setText(s.loop.popups.join("; "));
    m_loading = false;
    refreshStepList();
    // Show where it changed.
    int row = 0;
    const QList<LoopStep> &a = current.loop.steps, &b = s.loop.steps;
    while (row < a.size() && row < b.size() && a[row].toJson() == b[row].toJson())
        ++row;
    if (a.size() == b.size() && row == a.size())
        row = s.row;  // not a step
    selectStep(qMin(row, int(b.size()) - 1));
    m_last = now();
    m_changed = -2;
    setDirty(true);  // remembers nothing, as m_last is the same
    m_undoButton->setEnabled(!m_undo.isEmpty());
    m_redoButton->setEnabled(!m_redo.isEmpty());
}

void LoopsDialog::forgetChanges()
{
    m_undo.clear();
    m_redo.clear();
    m_last = now();
    m_changed = -2;
    m_undoButton->setEnabled(false);
    m_redoButton->setEnabled(false);
}

bool LoopsDialog::eventFilter(QObject *o, QEvent *e)
{
    if (e->type() == QEvent::ShortcutOverride) {
        auto *key = static_cast<QKeyEvent *>(e);
        if (key->matches(QKeySequence::Undo) || key->matches(QKeySequence::Redo)) {
            key->ignore();
            return true;  // so that it gets to the shortcuts of this window
        }
    }
    return QDialog::eventFilter(o, e);
}

void LoopsDialog::closeEvent(QCloseEvent *e)
{
    askToSave() ? e->accept() : e->ignore();
}

void LoopsDialog::reject() { close(); }

// ------------------------------------------------------------------- steps
void LoopsDialog::refreshStepList()
{
    const QSignalBlocker b(m_steps);
    const int row = m_steps->currentRow(), before = m_steps->count();
    const QList<int> selected = m_steps->selectedRows();
    m_steps->clear();
    const QList<Loop::Block> blocks = m_loop.blocks();
    QMap<QString, Loop> others;
    QHash<int, QString> wrong;  // with the loop that a step runs
    for (int i = 0; i < m_loop.steps.size(); ++i)
        if (m_loop.steps[i].type == "loop" && !m_loop.steps[i].text.isEmpty())
            wrong[i] = LoopStore::collect(m_loop.steps[i].text, {m_savedName}, &others);
    const QStringList known = LoopStore::variables(m_loop, others);
    for (int i = 0; i < m_loop.steps.size(); ++i) {
        const LoopStep &s = m_loop.steps[i];
        auto *item = new QListWidgetItem(s.describe(true), m_steps);
        item->setFlags(item->flags() & ~Qt::ItemIsDropEnabled);  // only between them
        item->setData(StepDelegate::DepthRole, blocks[i].depth);
        item->setData(StepDelegate::BlockRole, s.isBlock());
        item->setData(StepDelegate::GroupRole, s.type == "else" || s.type == "end_if" ? -1 : int(BlockPicker::groupOf(s.type)));
        const QString problem = !s.problem().isEmpty()         ? s.problem()
                                : !blocks[i].problem.isEmpty() ? blocks[i].problem
                                                               : !wrong[i].isEmpty()         ? wrong[i]
                                                               : m_loop.unknownVariable(i, known);
        if (!problem.isEmpty()) {
            item->setData(StepDelegate::ProblemRole, true);
            item->setData(StepDelegate::DetailRole, "incomplete");
            item->setToolTip(problem.toHtmlEscaped());
        } else if (s.describe(true) != s.defaultName(true)) {
            item->setToolTip(s.defaultName(true).toHtmlEscaped());
        }
    }
    m_steps->setCurrentRow(qMin(row, m_steps->count() - 1));
    if (m_steps->count() == before)  // such as while a name is typed
        for (int i : selected)
            m_steps->item(i)->setSelected(true);
    m_empty->setVisible(m_loop.steps.isEmpty());
    updateRun();
}

void LoopsDialog::selectStep(int row) { selectSteps({row}, row); }

void LoopsDialog::selectSteps(const QList<int> &rows, int current)
{
    {
        const QSignalBlocker b(m_steps);
        m_steps->setCurrentRow(current);
        for (int row : rows)
            if (auto *item = m_steps->item(row))
                item->setSelected(true);
    }
    showStep();
    selectionChanged();
}

// The step that can be edited is always one of the selected ones.
void LoopsDialog::selectionChanged()
{
    const QList<int> rows = m_steps->selectedRows();
    const int current = m_steps->currentRow();
    if (current >= 0 && !rows.contains(current)) {
        if (rows.isEmpty())
            m_steps->item(current)->setSelected(true);  // which comes back here
        else
            m_steps->setCurrentRow(rows.last(), QItemSelectionModel::NoUpdate);
    }
    const int n = int(m_steps->selectedRows().size());
    m_selected->setText((n > 1 ? QString("%1 selected, editing step %2").arg(n).arg(m_steps->currentRow() + 1) : QString("Selected step")).toUpper());
    m_up->setEnabled(!rows.isEmpty() && rows.first() > 0);
    m_down->setEnabled(!rows.isEmpty() && rows.last() < m_loop.steps.size() - 1);
}

void LoopsDialog::addBlock(const QString &kind)
{
    if (kind != "pick")
        return addStep(kind);
    if (phone().isEmpty() || !m_pick->isEnabled())
        return message(phone().isEmpty() ? "Connect a phone first." : "A loop is running on every phone.", false);
    addStep("tap");
    if (!pickFromScreen())
        goBack(&m_undo, &m_redo);
}

void LoopsDialog::addStep(const QString &kind)
{
    const QString type = kind.startsWith("if_") ? QString("if") : kind == "close_open_tab" ? QString("close_tab") : kind;
    LoopStep s;
    s.type = type;
    if (kind == "close_open_tab")
        s.from = "current";
    if (kind == "if_not_site")
        s.check = "not_site";
    if (kind == "if_equal" || kind == "if_not_equal") {
        s.check = "variable";
        s.compare = kind == "if_equal" ? "is" : "not";
    }
    if (kind == "if_element") {
        s.check = "element";
        s.seconds = 10;
    }
    if (kind == "if_tab" || kind == "if_not_tab")
        s.check = kind.mid(3);
    if (kind == "if_battery") {
        s.check = "battery";
        s.text = "20";
    }
    if (kind == "if_captcha")
        s.check = "captcha";
    if (type == "wait_captcha")
        s.seconds = kCaptchaSeconds;
    if (type == "wait_battery") {
        s.text = "50";
        s.seconds = 3600;
    }
    if (type == "open")
        s.text = "https://";
    if (type == "wait")
        s.seconds = 2;
    if (type == "command" || type == "set")
        s.seconds = 30;
    if (type == "sound")
        s.text = "chime";
    const int row = m_steps->currentRow() < 0 ? int(m_loop.steps.size()) : m_steps->currentRow() + 1;
    m_loop.steps.insert(row, s);
    if (type == "if") {
        m_loop.steps[row].seconds = 5;
        for (const char *part : {"end_if", "else"}) {
            LoopStep p;
            p.type = part;
            m_loop.steps.insert(row + 1, p);
        }
        if (kind == "if_captcha") {
            LoopStep wait;
            wait.type = "wait_captcha";
            wait.seconds = kCaptchaSeconds;
            m_loop.steps.insert(row + 1, wait);
        }
    }
    refreshStepList();
    selectStep(row);
    setDirty(true);
    if (m_form->isRowVisible(m_variable))
        m_variable->setFocus();
    else if (m_form->isRowVisible(m_id))
        m_id->setFocus();
    else if (m_form->isRowVisible(m_text))
        m_text->setFocus();
    if (type == "command")
        message("Commands run on this computer and can do anything you can. Only use ones that you understand.", true);
}

void LoopsDialog::moveStep(int by)
{
    QList<int> rows = m_steps->selectedRows();
    const int current = m_steps->currentRow();
    if (rows.isEmpty() || rows.first() + by < 0 || rows.last() + by >= m_loop.steps.size())
        return;
    if (by > 0)
        std::reverse(rows.begin(), rows.end());  // so that they don't pass each other
    for (int &row : rows) {
        m_loop.steps.swapItemsAt(row, row + by);
        row += by;
    }
    refreshStepList();
    selectSteps(rows, current + by);
    setDirty(true);
}

// An If takes along what is in it. Its Else and End if move alone, to change what that is.
QList<int> LoopsDialog::movedWith(const QList<int> &rows) const
{
    QSet<int> all;
    for (int row : rows) {
        const auto [first, count] = m_loop.steps[row].type == "if" ? m_loop.span(row) : QPair<int, int>(row, 1);
        for (int i = 0; i < count; ++i)
            all << first + i;
    }
    QList<int> sorted = all.values();
    std::sort(sorted.begin(), sorted.end());
    return sorted;
}

void LoopsDialog::moveSteps(const QList<int> &rows, int row, int to)
{
    const QList<int> selected = m_steps->selectedRows();
    QList<LoopStep> moved;
    for (int i = int(rows.size()) - 1; i >= 0; --i)
        moved.prepend(m_loop.steps.takeAt(rows[i]));
    QList<int> now;  // where the selected ones are then, without those that an If took along
    for (int i = 0; i < moved.size(); ++i) {
        m_loop.steps.insert(to + i, moved[i]);
        if (selected.contains(row) && selected.contains(rows[i]))
            now << to + i;
    }
    refreshStepList();
    selectSteps(now, to + int(rows.indexOf(row)));
    setDirty(true);
}

void LoopsDialog::duplicateStep()
{
    const QList<int> selected = m_steps->selectedRows();
    if (selected.isEmpty())
        return;
    // Else or End if alone would break the loop, so their If is copied too.
    QSet<int> all;
    for (int row : selected) {
        const auto [first, count] = m_loop.span(row);
        if (count == 1 && m_loop.steps[row].isBlock())
            return message("This part of an If can't be duplicated on its own.", false);
        for (int i = 0; i < count; ++i)
            all << first + i;
    }
    if (m_loop.steps.size() + all.size() > Loop::kMaxSteps)
        return message(QString("A loop can have up to %1 steps.").arg(Loop::kMaxSteps), false);
    QList<int> rows = all.values();
    std::sort(rows.begin(), rows.end());
    const int to = rows.last() + 1;
    QList<LoopStep> copy;
    for (int row : std::as_const(rows))
        copy << m_loop.steps[row];
    QList<int> now;
    for (int i = 0; i < copy.size(); ++i) {
        m_loop.steps.insert(to + i, copy[i]);
        now << to + i;
    }
    refreshStepList();
    selectSteps(selected.size() > 1 ? now : QList<int>{to}, to);
    setDirty(true);
}

void LoopsDialog::removeStep()
{
    const QList<int> selected = m_steps->selectedRows();
    if (selected.isEmpty())
        return;
    // An If goes together with its Else and End if. The steps in it stay, unless they are selected too.
    const QList<Loop::Block> blocks = m_loop.blocks();
    QSet<int> all(selected.begin(), selected.end());
    for (int row : selected)
        if (blocks[row].parts.size() > 1)
            for (int part : blocks[row].parts)
                all << part;
    QList<int> rows = all.values();
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (int row : std::as_const(rows))
        m_loop.steps.removeAt(row);
    refreshStepList();
    selectStep(qMin(selected.first(), int(m_loop.steps.size()) - 1));
    setDirty(true);
}

QStringList LoopsDialog::variableNames() const
{
    QMap<QString, Loop> others;
    for (const LoopStep &s : m_loop.steps)
        if (s.type == "loop" && !s.text.isEmpty())
            LoopStore::collect(s.text, {m_savedName}, &others);
    return LoopStore::variables(m_loop, others);
}

void LoopsDialog::fillInner(const QString &chosen)
{
    m_inner->clear();
    m_inner->addItem("Choose a loop", QString());
    for (const QString &name : LoopStore::names())
        if (name != m_savedName)
            m_inner->addItem(name, name);
    if (!chosen.isEmpty() && m_inner->findData(chosen) < 0)
        m_inner->addItem(chosen + " (missing)", chosen);
    m_inner->setCurrentIndex(m_inner->findData(chosen));
}

void LoopsDialog::showStep()
{
    const int row = m_steps->currentRow();
    const bool any = row >= 0 && row < m_loop.steps.size();
    const LoopStep s = any ? m_loop.steps[row] : LoopStep{};
    m_loading = true;
    m_type->setCurrentIndex(m_type->findData(s.type));
    m_check->setCurrentIndex(m_check->findData(s.check));
    m_variable->setText(s.name);
    m_from->setCurrentIndex(qMax(0, m_from->findData(s.from)));
    const int openTab = m_tabBy->findData("current");
    if (s.type == "close_tab" && openTab < 0)
        m_tabBy->addItem("The open tab", "current");
    else if (s.type != "close_tab" && openTab >= 0)
        m_tabBy->removeItem(openTab);
    m_tabBy->setCurrentIndex(qMax(0, m_tabBy->findData(s.from)));
    m_compare->setCurrentIndex(m_compare->findData(s.compare));
    m_text->setText(s.type == "sound" || s.type == "loop" ? QString() : s.text);
    fillInner(s.type == "loop" ? s.text : QString());
    m_sound->setValue(s.type == "sound" ? s.text : QString("chime"));
    m_index->setValue(s.index);
    m_id->setText(s.id);
    m_x->setValue(s.x);
    m_y->setValue(s.y);
    m_width->setValue(s.width);
    m_height->setValue(s.height);
    m_direction->setCurrentIndex(m_direction->findData(s.direction));
    m_count->setRange(1, s.type == "rerun" ? Loop::kMaxRounds : 100);
    m_count->setValue(s.count);
    m_key->setCurrentIndex(m_key->findData(s.key));
    m_seconds->setRange(0, s.maxSeconds());
    m_seconds->setValue(s.seconds);
    m_onFail->setCurrentIndex(m_onFail->findData(s.onFail));
    m_tabId->setText(s.tabId);
    m_label->setText(s.label);
    m_label->setPlaceholderText(s.defaultName(true));
    m_loading = false;

    const QString t = any ? s.type : QString();
    const bool tab = any && (s.isTab() || s.checksTab());
    const bool text = t.startsWith("open") || t == "tap" || t == "type" || t == "wait_page" || t == "wait_text"
                      || (t == "if" && s.checkHasText()) || t == "command" || t == "set" || t == "wait_battery" || t == "name_tab" || (any && s.isTabText());
    const bool compares = t == "if" && s.check == "variable";
    m_form->setRowVisible(m_label, any && t != "else" && t != "end_if");
    m_form->setRowVisible(m_type, any && !s.isBlock());
    m_form->setRowVisible(m_check, t == "if");
    m_form->setRowVisible(m_variable, t == "set" || compares);
    m_form->setRowVisible(m_from, t == "set");
    m_form->setRowVisible(m_compare, compares);
    m_form->setRowVisible(m_text, text);
    m_form->setRowVisible(m_id, any && s.isById());
    m_form->setRowVisible(m_inner, t == "loop");
    m_insert->setVisible(text);
    m_form->setRowVisible(m_tabBy, tab);
    m_form->setRowVisible(m_tabId, t.startsWith("open"));
    m_form->setRowVisible(m_index, t == "tap" || (any && s.isTabNumber()) || (any && s.isTab() && !s.isOpenTab() && !s.isTabId()));
    if (auto *l = qobject_cast<QLabel *>(m_form->labelForField(m_index)))
        l->setText(s.isTabNumber() ? "Number" : "Match");
    m_index->setToolTip(s.isTabNumber() ? "Its place in the tab overview. It changes when tabs are opened, closed or moved."
                        : tab           ? "If several tabs have this text: which one"
                                        : "If several things on the page have this text: which one");
    m_form->setRowVisible(m_x, t == "tap_at" || t == "tap_area");
    m_form->setRowVisible(m_y, t == "tap_at" || t == "tap_area");
    m_form->setRowVisible(m_width, t == "tap_area");
    m_form->setRowVisible(m_height, t == "tap_area");
    m_form->setRowVisible(m_direction, t == "swipe");
    m_form->setRowVisible(m_sound, t == "sound");
    m_form->setRowVisible(m_count, t == "swipe" || t == "sound" || t == "rerun");
    if (auto *l = qobject_cast<QLabel *>(m_form->labelForField(m_count)))
        l->setText(t == "rerun" ? "At most" : "Times");
    m_count->setToolTip(t == "rerun" ? "How often this step can rerun the loop. After that, the loop goes on with the next step."
                                     : QString());
    m_form->setRowVisible(m_key, t == "key");
    m_form->setRowVisible(m_seconds, t == "wait" || t.startsWith("open") || t == "tab" || (t == "if" && s.checkWaits()) || (any && (s.isCommand() || s.isRead())) || t.startsWith("wait_"));
    m_form->setRowVisible(m_onFail, any && !s.isBlock() && t != "wait" && t != "rerun" && t != "stop");
    if (auto *l = qobject_cast<QLabel *>(m_form->labelForField(m_seconds)))
        l->setText(t == "wait" ? "Time" : t == "if" && s.check != "command" ? "Wait up to" : "Give up after");
    labelText(s);
    m_pick->setVisible(t == "tap" || t == "tap_area" || t == "tap_element" || t == "tap_at" || (tab && !s.isOpenTab() && !s.hasTabId()) || t == "wait_text" || (any && s.isRead())
                       || (any && s.looksAtPage()));
    m_pick->setText(tab ? "PICK FROM OPEN TABS" : "PICK FROM SCREEN");
    m_pick->setToolTip(tab ? "Choose from the tabs that are open now" : "Click something on a picture of the phone's screen");
    m_test->setVisible(any && t != "else" && t != "end_if" && t != "rerun" && t != "stop");
    m_remove->setToolTip(s.isBlock() ? "Remove the If, Else and End if, but keep the steps in between that aren't selected" : "Remove the selected steps");
    const QList<int> selected = m_steps->selectedRows();
    m_up->setEnabled(any && !selected.isEmpty() && selected.first() > 0);
    m_down->setEnabled(any && !selected.isEmpty() && selected.last() < m_loop.steps.size() - 1);
    m_remove->setEnabled(any);
    m_duplicate->setEnabled(any);
}

void LoopsDialog::labelText(const LoopStep &s)
{
    const QString what = s.isCommand() ? QString("command") : s.type == "if" ? s.check : s.type;
    QString label = "Text", example, tip;
    if (what == "open") {
        label = "Address";
    } else if (what == "open_random") {
        label = "Addresses";
        example = "https://example.com, https://example.org/page";
        tip = "Separated by commas or spaces. Each time, the step opens one of them at random.\n"
              "In an If, {random_site} stands for the site of that address.";
    } else if (what == "wait_page") {
        label = "Address has";
    } else if (what.endsWith("site")) {
        label = "Sites";
        example = "example.com, example.org";
        tip = "One or more sites, separated by commas. Parts such as m.example.com are included.\n"
              "{random_site} is the site that Open a random address chose.";
    } else if (s.hasTabId()) {
        label = "Tab ID";
        example = "news";
        tip = s.type == "name_tab" ? "Other steps can then switch to the tab that is shown now, or close it, with this ID"
                                   : "The Tab ID that a step gave the tab, such as Open an address";
    } else if (s.isTab() || s.checksTab()) {
        example = "example.com";
        tip = "A part of the address or title of the tab";
    } else if (what == "variable") {
        label = "Value";
        example = "5";
        tip = "Two numbers are compared as numbers, anything else as text, ignoring capitals.\n"
              "Leave it empty to check for no value. Use {name} for the value of another variable.";
    } else if (what == "set" && s.from == "add") {
        label = "Number";
        example = "1";
        tip = "Use a minus sign to subtract. A variable without a value counts as 0.";
    } else if (what == "set" && s.from == "list") {
        label = "List";
        example = "red, green, blue";
        tip = "Separated by commas. The first round uses the first, and after the last it starts again.";
    } else if (s.isRead()) {
        label = "After";
        example = "Total:";
        tip = "The text in front of the value, on the same line. If the page shows \"Total: 25 EUR\",\n"
              "then Total: gives 25 EUR. Waits until there is a value.";
    } else if (what == "battery" || what == "wait_battery") {
        label = "Percent";
        example = "20";
        tip = "The level that the phone reports, 1 to 100";
    } else if (what == "set") {
        label = "Value";
    } else if (what == "round") {
        label = "Rounds";
        example = "1, 4-6, every 10";
        tip = "Rounds, ranges and \"every\" with a number, separated by commas";
    } else if (what == "time") {
        label = "Between";
        example = "09:00-17:30";
        tip = "On this computer's clock. It can go past midnight, such as 22:00-06:00.";
    } else if (what == "command") {
        label = "Command";
        example = s.type == "if" ? "test -e ~/go.txt" : s.type == "set" ? "date +%s" : "notify-send \"Round $ANT_ROUND\"";
        tip = "Runs in bash, in your home folder. It can use $ANT_URL, $ANT_TITLE, $ANT_ROUND, $ANT_LOOP and $ANT_SERIAL_NO, and your own variables, such as $ANT_COUNT for count.";
    }
    if (auto *l = qobject_cast<QLabel *>(m_form->labelForField(m_text)))
        l->setText(label);
    m_text->setPlaceholderText(example);
    m_text->setToolTip(tip);
}

void LoopsDialog::readStep()
{
    const int row = m_steps->currentRow();
    if (m_loading || row < 0 || row >= m_loop.steps.size())
        return;
    LoopStep &s = m_loop.steps[row];
    const QString type = s.isBlock() ? s.type : m_type->currentData().toString();
    const QString id = m_id->text().trimmed().toLower();
    if (s.type != type || s.id != id)
        s.element.clear();  // it was about the element before
    s.type = type;
    s.id = id;
    s.check = m_check->currentData().toString();
    s.name = m_variable->text().trimmed();
    s.from = (s.isTab() || s.checksTab() ? m_tabBy : m_from)->currentData().toString();
    if (s.type != "close_tab" && s.from == "current")  // it was to close it before
        s.from = "text";
    s.compare = m_compare->currentData().toString();
    labelText(s);
    s.text = s.type == "sound" ? m_sound->value() : s.type == "loop" ? m_inner->currentData().toString() : m_text->text();
    s.index = m_index->value();
    s.x = m_x->value();
    s.y = m_y->value();
    s.width = m_width->value();
    s.height = m_height->value();
    s.direction = m_direction->currentData().toString();
    s.count = s.type == "rerun" ? m_count->value() : qMin(m_count->value(), 100);
    s.key = m_key->currentData().toString();
    s.seconds = m_seconds->value();
    s.onFail = m_onFail->currentData().toString();
    s.tabId = m_tabId->text();
    s.label = m_label->text();
    m_label->setPlaceholderText(s.defaultName(true));
    refreshStepList();
    setDirty(true);
}

void LoopsDialog::fillVariableMenu()
{
    QMenu *menu = m_insert->menu();
    menu->clear();
    const int row = m_steps->currentRow();
    const bool command = row >= 0 && row < m_loop.steps.size() && m_loop.steps[row].isCommand();
    auto add = [&](const QString &name) {
        const QString text = command ? "\"$ANT_" + name.toUpper() + '"' : '{' + name + '}';
        menu->addAction(text, this, [this, text] {
            m_text->insert(text);
            m_text->setFocus();
            readStep();
        });
    };
    for (const QString &name : variableNames())
        if (Variables::nameProblem(name).isEmpty())
            add(name);
    if (!menu->isEmpty())
        menu->addSeparator();
    for (const QString &name : Variables::builtIn())
        add(name);
}

// -------------------------------------------------------- pick from screen
void LoopsDialog::pick()
{
    if (phoneToPick().isEmpty())
        return message("Connect a phone first.", false);
    const int row = m_steps->currentRow();
    if (row < 0)
        return;
    if (!m_loop.steps[row].isTab() && !m_loop.steps[row].checksTab()) {
        pickFromScreen();
        return;
    }
    chooseTab();
}

// The chosen phone, or another one if a loop is running on it. Empty = there is none.
QString LoopsDialog::phoneToPick() const
{
    if (!phone().isEmpty() && !m_runner->isRunning(phone()))
        return phone();
    for (int i = 0; i < m_phone->count(); ++i)
        if (!m_runner->isRunning(m_phone->itemData(i).toString()))
            return m_phone->itemData(i).toString();
    return {};
}

// Returns false if nothing was chosen.
bool LoopsDialog::pickFromScreen()
{
    const int row = m_steps->currentRow();
    if (row < 0)
        return false;
    const LoopStep step = m_loop.steps[row];
    const auto want = step.type == "tap" ? ScreenPicker::Element : step.type == "tap_at" ? ScreenPicker::Point : step.type == "tap_area" ? ScreenPicker::Area : step.isById() ? ScreenPicker::Id : ScreenPicker::Text;
    ScreenPicker dlg(m_manager, phoneToPick(), want, this);
    if (dlg.exec() != QDialog::Accepted || m_steps->currentRow() != row)
        return false;
    selectPhone(dlg.serial());  // to test the step there
    const QPoint p = dlg.point();
    if (!dlg.id().isEmpty()) {
        LoopStep &s = m_loop.steps[row];
        if (!s.isById())
            s.type = "tap_element";
        s.id = dlg.id();
        s.element = dlg.label();
        refreshStepList();
        showStep();
        m_changed = -2;  // to undo on its own
        setDirty(true);
        return true;
    }
    if (dlg.area().isValid()) {
        LoopStep &s = m_loop.steps[row];
        s.type = "tap_area";
        s.x = dlg.area().x();
        s.y = dlg.area().y();
        s.width = dlg.area().width();
        s.height = dlg.area().height();
        s.element = dlg.kind();
        refreshStepList();
        showStep();
        m_changed = -2;  // to undo on its own
        setDirty(true);
        return true;
    }
    if (dlg.text().isEmpty()) {
        m_type->setCurrentIndex(m_type->findData("tap_at"));  // if it wasn't yet
        m_x->setValue(p.x());
        m_y->setValue(p.y());
        return true;
    }
    QString text = dlg.text();
    if (step.isRead() && text.contains(':'))
        text = text.section(':', 0, 0) + ':';  // what follows is the value
    m_text->setText(text);
    if (want == ScreenPicker::Element)
        m_index->setValue(1);
    readStep();
    if (want == ScreenPicker::Element && dlg.isElement())
        findIndex(text, p.x(), p.y(), 1);
    return true;
}

void LoopsDialog::chooseTab()
{
    const int row = m_steps->currentRow();
    if (row < 0 || (!m_loop.steps[row].isTab() && !m_loop.steps[row].checksTab()))
        return;
    QDialog dlg(this);
    dlg.setWindowTitle("Pick from open tabs");
    dlg.resize(560, 460);
    auto *lay = new QVBoxLayout(&dlg);
    auto *phones = new PhoneChooser(m_manager, phoneToPick());
    lay->addWidget(phones);
    auto *list = new QListWidget;
    list->setObjectName("elements");
    lay->addWidget(list);
    auto *status = new QLabel;
    status->setWordWrap(true);
    status->setTextFormat(Qt::PlainText);
    lay->addWidget(status);
    QJsonArray tabs;
    int reading = 0;  // to ignore the answer of the phone that was chosen before
    const auto read = [&](const QString &serial) {
        const int now = ++reading;
        tabs = {};
        list->clear();
        if (serial.isEmpty())
            return status->setText("This phone is no longer connected. Connect it again, or choose another one.");
        status->setText("Reading the tabs…");
        m_manager->touchAsync(serial, "tabs", {}, &dlg, [&, now](const QJsonObject &r) {
            if (now != reading)
                return;
            status->setText(r.value("ok").toBool() ? QString() : r.value("error").toString());
            tabs = r.value("tabs").toArray();
            for (const auto &v : std::as_const(tabs)) {
                const QJsonObject t = v.toObject();
                auto *item = new QListWidgetItem(QString("%1  %2\n%3").arg(t.value("number").toInt()).arg(t.value("title").toString(),
                                                                           t.value("url").toString().left(200)), list);
                item->setData(Qt::UserRole, t);
            }
        });
    };
    connect(phones, &PhoneChooser::chosen, &dlg, read);
    read(phones->serial());
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(list, &QListWidget::itemDoubleClicked, &dlg, &QDialog::accept);
    lay->addWidget(bb);
    if (dlg.exec() != QDialog::Accepted || !list->currentItem())
        return;
    selectPhone(phones->serial());  // to test the step there
    const QJsonObject chosen = list->currentItem()->data(Qt::UserRole).toJsonObject();
    if (m_loop.steps[row].isTabNumber())
        return m_index->setValue(chosen.value("number").toInt());
    // Without braces, as those stand for variables. Which of the tabs with this text it is:
    const QString text = chosen.value("url").toString().section(QRegularExpression("[{}]"), 0, 0);
    int index = 0;
    for (const auto &v : std::as_const(tabs)) {
        const QJsonObject t = v.toObject();
        if (t.value("url").toString().contains(text, Qt::CaseInsensitive)
            || t.value("title").toString().contains(text, Qt::CaseInsensitive))
            ++index;
        if (t.value("number") == chosen.value("number"))
            break;
    }
    m_text->setText(text);
    m_index->setValue(qMax(1, index));
    readStep();
}

// Several things can match the text, so find out which match the chosen one is.
void LoopsDialog::findIndex(const QString &text, int x, int y, int index)
{
    m_manager->touchAsync(phone(), "find", {{"text", text}, {"index", QString::number(index)}}, this,
                          [=, this](const QJsonObject &r) {
        if (m_text->text() != text)
            return;  // changed in the meantime
        const QJsonObject e = r.value("elements").toArray().first().toObject();
        if (e.value("x").toInt() == x && e.value("y").toInt() == y && r.value("ok").toBool())
            m_index->setValue(index);
        else if (r.value("ok").toBool() && index < 30)
            findIndex(text, x, y, index + 1);
        else
            message("The page changed. Check which match is the right one with TEST THIS STEP.", false);
    });
}

// --------------------------------------------------------------------- run
void LoopsDialog::setDevices(const DeviceList &devices)
{
    const QString before = phone();
    QStringList serials;
    for (const Device &d : devices)
        if (d.online())
            serials << d.serial;
    QStringList now;
    for (int i = 0; i < m_phone->count(); ++i)
        now << m_phone->itemData(i).toString();
    if (serials != now) {
        const QSignalBlocker b(m_phone);
        m_phone->clear();
        for (const Device &d : devices)
            if (d.online())
                m_phone->addItem(PhoneChooser::nameOf(d, devices), d.serial);
        m_phone->setCurrentIndex(qMax(0, m_phone->findData(before)));
    }
    updateRun();
}

void LoopsDialog::selectPhone(const QString &serial)
{
    const int i = m_phone->findData(serial);
    if (i >= 0)
        m_phone->setCurrentIndex(i);
}

QString LoopsDialog::phone() const { return m_phone->currentData().toString(); }

void LoopsDialog::run(const Loop &loop, const Variables::Map &variables, bool test)
{
    QString error;
    if (m_runner->start(phone(), loop, &error, variables, test))
        message({}, true);
    else
        message("Not started: " + error, false);
    updateRun();
}

// The row of the first step that the runner's results are about, or -1 if they
// are about other steps than the ones shown.
int LoopsDialog::firstRow(const QString &serial) const
{
    const QList<LoopStep> ran = m_runner->steps(serial);
    const bool test = m_testRow >= 0 && m_testSerial == serial;
    const int first = test ? m_testRow : 0, count = test ? 1 : int(ran.size());
    if (ran.isEmpty() || first + count > m_loop.steps.size() || (!test && count != m_loop.steps.size()))
        return -1;
    for (int i = 0; i < count; ++i)
        if (ran[i].toJson() != m_loop.steps[first + i].toJson())
            return -1;
    return test || m_runner->status(serial).value("loop").toString() == m_savedName ? first : -1;
}

// "4 s", "1:05" or "2:01:05"
static QString duration(qint64 ms)
{
    const qint64 s = qMax<qint64>(0, ms) / 1000;
    if (s < 60)
        return QString("%1 s").arg(s);
    const QString rest = QString("%1:%2").arg(s / 60 % 60, s < 3600 ? 1 : 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
    return s < 3600 ? rest : QString::number(s / 3600) + ':' + rest;
}

static QDateTime timeOf(const QJsonObject &status, const char *key)
{
    return QDateTime::fromString(status.value(key).toString(), Qt::ISODateWithMs);
}

void LoopsDialog::showResults(const QJsonObject &status, int first)
{
    static const QHash<QString, StepDelegate::State> states = {
        {"done", StepDelegate::Done},     {"skipped", StepDelegate::Skipped}, {"failed", StepDelegate::Failed},
        {"yes", StepDelegate::Yes},       {"no", StepDelegate::No},           {"stopped", StepDelegate::Stopped},
    };
    const bool running = status.value("running").toBool();
    const QJsonArray results = status.value("results").toArray();
    const int current = running && !status.value("pausing").toBool() ? status.value("step").toInt() - 1 : -1;
    const int count = first < 0 ? 0 : m_testRow >= 0 ? 1 : int(m_loop.steps.size());
    for (int row = 0; row < m_steps->count(); ++row) {
        QListWidgetItem *item = m_steps->item(row);
        const int i = row - first;
        auto state = StepDelegate::Idle;
        QString detail;
        if (first >= 0 && i >= 0 && i < count) {
            const QString result = results.at(i).toString();
            state = i == current ? StepDelegate::Running
                                 : states.value(result, running ? StepDelegate::Todo : StepDelegate::Idle);
            if (i == current)
                detail = duration(timeOf(status, "step_started").msecsTo(QDateTime::currentDateTime()));
            else if (result == "yes" || result == "no" || result == "skipped" || result == "failed" || result == "stopped")
                detail = result;
        }
        if (item->data(StepDelegate::ProblemRole).toBool())
            detail = "incomplete";
        // Flash briefly when the state just changed (Running / Done / Failed / yes / no).
        const auto prevState = m_prevStepState.value(row, StepDelegate::Idle);
        if (state != prevState && state != StepDelegate::Idle) {
            if (m_flashAnims.contains(row)) {
                m_flashAnims[row]->stop();
                m_flashAnims[row]->deleteLater();
            }
            auto *anim = new QVariantAnimation(this);
            anim->setDuration(300);
            anim->setStartValue(0.0);
            anim->setEndValue(1.0);
            anim->setEasingCurve(QEasingCurve::OutQuad);
            connect(anim, &QVariantAnimation::valueChanged, this, [this, row, anim](const QVariant &v) {
                if (auto *item = m_steps->item(row))
                    item->setData(StepDelegate::FlashRole, v.toReal());
                m_steps->viewport()->update();
            });
            connect(anim, &QVariantAnimation::finished, this, [this, row, anim] {
                if (auto *item = m_steps->item(row))
                    item->setData(StepDelegate::FlashRole, 0.0);
                m_steps->viewport()->update();
                m_flashAnims.remove(row);
                anim->deleteLater();
            });
            m_flashAnims[row] = anim;
            anim->start(QAbstractAnimation::DeleteWhenStopped);
        }
        m_prevStepState[row] = state;
        // Unchanged data is not redrawn.
        item->setData(StepDelegate::StateRole, state);
        item->setData(StepDelegate::DetailRole, detail);
        item->setData(Qt::AccessibleTextRole, detail.isEmpty() ? item->text() : item->text() + ", "
                                              + (state == StepDelegate::Running ? QString("running") : detail));
    }
    const int row = first >= 0 && current >= 0 ? first + current : -1;
    if (row != m_followed && row >= 0 && row < m_steps->count())
        m_steps->scrollToItem(m_steps->item(row));
    m_followed = row;
}

void LoopsDialog::updateRun()
{
    const QString serial = phone();
    const QJsonObject s = m_runner->status(serial);
    const bool running = s.value("running").toBool(), ran = !s.value("loop").isNull() && !serial.isEmpty();
    const bool failed = s.value("error").isString(), stopped = s.value("stopped").toBool();
    m_start->setEnabled(!serial.isEmpty() && !running && !m_loop.steps.isEmpty());
    m_test->setEnabled(!serial.isEmpty() && !running);
    m_pick->setEnabled(!phoneToPick().isEmpty());
    m_stop->setEnabled(running);
    const bool waiting = running && s.value("captcha").toBool();
    m_continue->setVisible(waiting);

    const int first = firstRow(serial);
    showResults(s, first);

    // state, what it is doing, and how far it is
    const auto [word, color] = serial.isEmpty() ? std::pair{"NO PHONE", Amber}
                               : waiting        ? std::pair{"WAITING", Amber}
                               : running        ? std::pair{"RUNNING", Green}
                               : !ran           ? std::pair{"READY", LegendDim}
                               : failed         ? std::pair{"FAILED", Amber}
                               : stopped        ? std::pair{"STOPPED", LegendDim}
                                                : std::pair{"FINISHED", Green};
    m_state->setText(word);
    const QString stateStyle = QString("color: %1; border: 1px solid %1; border-radius: 3px;").arg(color);
    if (m_state->styleSheet() != stateStyle)
        m_state->setStyleSheet(stateStyle);

    const int round = s.value("round").toInt(), rounds = s.value("rounds").toInt();
    const int step = s.value("step").toInt(), steps = qMax(1, s.value("steps").toInt());
    QString doing, info;
    if (serial.isEmpty()) {
        doing = "Connect a phone to run loops.";
    } else if (!ran) {
        doing = "Press START to run this loop.";
    } else {
        const QString name = s.value("loop").toString();
        doing = name + ": " + s.value("doing").toString();
        if (!running && s.value("condition").isBool())
            doing += s.value("condition").toBool() ? ". Last If: yes" : ". Last If: no";
        const QString output = m_runner->output(serial);
        if (!running && !failed && !output.isEmpty())
            doing += "\nOutput: " + output.section('\n', -1).left(150);
        if (running && first < 0)
            doing += name == m_savedName ? "\nThis run started before your changes." : "\nYou are looking at another loop.";
        const QDateTime end = running ? QDateTime::currentDateTime() : timeOf(s, "ended");
        info = QString("Round %1%2   %3").arg(round).arg(rounds ? QString(" of %1").arg(rounds) : QString(),
                                                        duration(timeOf(s, "started").msecsTo(end)));
    }
    m_doing->setText(doing);
    const QString all = serial.isEmpty() ? QString() : m_runner->output(serial).right(3000);
    m_doing->setToolTip(all.isEmpty() ? doing.toHtmlEscaped() : "<pre>" + all.toHtmlEscaped() + "</pre>");
    m_info->setText(info);
    QStringList values;
    const Variables::Map variables = m_runner->variables(serial);
    for (auto it = variables.begin(); it != variables.end(); ++it)
        values << it.key() + " = " + (it.value().size() > 40 ? it.value().left(40) + "…" : it.value());
    m_values->setText("Variables: " + values.join("     "));
    m_values->setToolTip(values.join('\n').toHtmlEscaped().replace('\n', "<br>"));
    m_values->setVisible(!values.isEmpty());

    // Without a last round, the bar shows the progress of the current one.
    const bool pausing = s.value("pausing").toBool();
    const int done = pausing ? steps : qMax(0, step - 1);
    if (m_progress->property("failed").toBool() != failed) {
        m_progress->setProperty("failed", failed);
        m_progress->style()->polish(m_progress);
    }
    m_progress->setRange(0, 1000);
    m_progress->setValue(!ran ? 0 : !running && !failed && !stopped ? 1000
                         : rounds ? int(1000.0 * (qMax(0, round - 1) + double(done) / steps) / rounds) : 1000 * done / steps);

    // a mark at each loop that is running on some phone
    QSet<QString> active;
    for (int i = 0; i < m_phone->count(); ++i) {
        const QJsonObject o = m_runner->status(m_phone->itemData(i).toString());
        if (o.value("running").toBool())
            active << o.value("loop").toString();
    }
    static const auto icon = [](StepDelegate::State state) {
        QPixmap pix(28, 28);
        pix.setDevicePixelRatio(2);
        pix.fill(Qt::transparent);
        QPainter p(&pix);
        p.setRenderHint(QPainter::Antialiasing);
        StepDelegate::drawMark(&p, QRectF(0, 0, 14, 14), state);
        return QIcon(pix);
    };
    static const QIcon on = icon(StepDelegate::Running), off = icon(StepDelegate::Idle);
    for (int i = 0; i < m_names->count(); ++i) {
        QListWidgetItem *item = m_names->item(i);
        const bool a = active.contains(item->text());
        if (item->icon().isNull() || item->data(Qt::UserRole).toBool() != a) {
            item->setIcon(a ? on : off);
            item->setData(Qt::UserRole, a);
            item->setToolTip(item->text().toHtmlEscaped() + (a ? ", running" : ""));
        }
    }
    running ? (m_clock->isActive() ? void() : m_clock->start()) : m_clock->stop();
}

void LoopsDialog::message(const QString &text, bool ok)
{
    m_message->setText(text);
    m_message->setStyleSheet("color: " + (ok ? LegendDim : Amber) + ";");
}
