#pragma once

#include "../Touch.h"

#include <QDialog>
#include <QJsonObject>

class DeviceManager;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

// Touch control for one phone: lists what is on Chromium's screen, and taps,
// swipes and types there. Not modal, so several phones can be open at once.
class TouchDialog : public QDialog
{
    Q_OBJECT
public:
    TouchDialog(DeviceManager *manager, const QString &serial, const QString &title, QWidget *parent = nullptr);

private:
    void send(const QString &command, const Touch::Params &params);
    void read();
    void tapSelected();
    void onResult(const QString &command, const QJsonObject &result);
    void showElements(const QJsonArray &elements);
    void setRunning(bool running);
    void updateButtons();

    DeviceManager *m_manager;
    QString m_serial;
    bool m_running = false;
    QTreeWidget *m_list;
    QLabel *m_status;
    QCheckBox *m_all;
    QLineEdit *m_tapText, *m_typeText;
    QPushButton *m_tap;
    QList<QWidget *> m_controls;
};
