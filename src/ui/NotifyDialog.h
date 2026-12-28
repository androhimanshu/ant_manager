#pragma once

#include "../Config.h"

#include <QDialog>

class Notifier;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;

// Sets up messages to people's own phones.
class NotifyDialog : public QDialog
{
    Q_OBJECT
public:
    NotifyDialog(const Config::Notify &config, Notifier *notifier, QWidget *parent = nullptr);
    Config::Notify config() const;

private:
    void update();
    void test();
    void say(const QString &text, bool problem);

    Notifier *m_notifier;
    QCheckBox *m_on, *m_failed, *m_person, *m_finished, *m_reason;
    QLineEdit *m_server, *m_topic;
    QLabel *m_status;
    QPushButton *m_test, *m_save;
};
