#include "NotifyDialog.h"

#include "../Notifier.h"
#include "Theme.h"
#include "Widgets.h"

#include <QCheckBox>
#include <QClipboard>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

using namespace Theme;

NotifyDialog::NotifyDialog(const Config::Notify &c, Notifier *notifier, QWidget *parent) : QDialog(parent), m_notifier(notifier)
{
    setWindowTitle("Phone notifications");
    setMinimumWidth(500);
    auto *lay = new QVBoxLayout(this);
    lay->setContentsMargins(20, 20, 20, 20);
    lay->setSpacing(10);
    const auto text = [&](const QString &t, const QString &color = Legend) {
        auto *l = new QLabel(t);
        l->setWordWrap(true);
        l->setStyleSheet("color: " + color + ";");
        lay->addWidget(l);
        return l;
    };

    m_on = new QCheckBox("Send notifications to my phone");
    m_on->setChecked(c.on);
    lay->addWidget(m_on);
    lay->addSpacing(4);
    lay->addWidget(makeLegend("Set up", 10, LegendDim));
    text("1.  Install the free app ntfy on your phone. It needs no account.");
    text("2.  In the app, press + and subscribe to this topic:");
    auto *row = new QHBoxLayout;
    m_topic = new QLineEdit(c.topic.isEmpty() ? Notifier::newTopic() : c.topic);
    m_topic->setFont(monoFont(13));
    auto *copy = new QPushButton("COPY");
    connect(copy, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(m_topic->text());
        say("Copied.", false);
    });
    auto *fresh = new QPushButton("NEW");
    fresh->setToolTip("Make another one, such as after somebody else has seen it");
    connect(fresh, &QPushButton::clicked, this, [this] { m_topic->setText(Notifier::newTopic()); });
    row->addWidget(m_topic, 1);
    row->addWidget(copy);
    row->addWidget(fresh);
    lay->addLayout(row);
    text("Keep it to yourself. Anyone who knows it can read your notifications.", LegendDim);
    auto *third = new QHBoxLayout;
    third->addWidget(new QLabel("3.  Check that it arrives:"));
    m_test = new QPushButton("SEND A TEST");
    connect(m_test, &QPushButton::clicked, this, &NotifyDialog::test);
    third->addWidget(m_test);
    third->addStretch();
    lay->addLayout(third);

    lay->addSpacing(6);
    lay->addWidget(makeLegend("When", 10, LegendDim));
    m_failed = new QCheckBox("A loop failed, or the schedule could not start it");
    m_failed->setChecked(c.failed);
    m_person = new QCheckBox("A loop waits for a person at a CAPTCHA");
    m_person->setChecked(c.person);
    m_finished = new QCheckBox("A loop finished");
    m_finished->setChecked(c.finished);
    m_reason = new QCheckBox("Include the step and the reason");
    m_reason->setToolTip("They can have texts and addresses of the page");
    m_reason->setChecked(c.reason);
    for (QCheckBox *b : {m_failed, m_person, m_finished})
        lay->addWidget(b);

    lay->addSpacing(6);
    lay->addWidget(makeLegend("What is sent", 10, LegendDim));
    text("The name of the loop and the phone go through the server below, whose owner can read them.", LegendDim);
    lay->addWidget(m_reason);
    auto *server = new QHBoxLayout;
    server->addWidget(new QLabel("Server"));
    m_server = new QLineEdit(c.server);
    m_server->setToolTip("ntfy.sh is the public one. You can also run your own.");
    server->addWidget(m_server, 1);
    lay->addLayout(server);

    m_status = text({});
    m_status->setMinimumHeight(34);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *cancel = new QPushButton("CANCEL");
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    m_save = new QPushButton("SAVE");
    m_save->setObjectName("start");
    m_save->setDefault(true);
    connect(m_save, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addWidget(cancel);
    buttons->addWidget(m_save);
    lay->addLayout(buttons);
    for (QPushButton *b : {copy, fresh, m_test, cancel})
        b->setAutoDefault(false);
    for (QLineEdit *e : {m_topic, m_server})
        connect(e, &QLineEdit::textChanged, this, &NotifyDialog::update);
    connect(m_on, &QCheckBox::toggled, this, &NotifyDialog::update);
    update();
}

Config::Notify NotifyDialog::config() const
{
    Config::Notify c;
    c.on = m_on->isChecked();
    c.server = m_server->text().trimmed();
    c.topic = m_topic->text().trimmed();
    c.failed = m_failed->isChecked();
    c.person = m_person->isChecked();
    c.finished = m_finished->isChecked();
    c.reason = m_reason->isChecked();
    return c;
}

void NotifyDialog::say(const QString &text, bool problem)
{
    m_status->setStyleSheet("color: " + (problem ? Amber : Legend) + ";");
    m_status->setText(text);
}

void NotifyDialog::update()
{
    const QString problem = Notifier::problem(config());
    m_test->setEnabled(problem.isEmpty());
    m_save->setEnabled(problem.isEmpty() || !m_on->isChecked());
    say(problem, true);
}

void NotifyDialog::test()
{
    m_test->setEnabled(false);
    say("Sending…", false);
    m_notifier->test(config(), this, [this](const QString &error) {
        m_test->setEnabled(true);
        if (!error.isEmpty())
            return say("Not sent: " + error + ".", true);
        say(m_on->isChecked() ? QString("Sent. It should be on your phone in a few seconds.")
                              : QString("Sent. To get them from loops too, tick the box at the top."), false);
    });
}
