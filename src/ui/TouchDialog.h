#pragma once

#include "../Touch.h"

#include <QDialog>
#include <QJsonObject>

#include <functional>

class DeviceManager;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class LiveScreen;

// Touch control for one phone: shows its screen live, where the mouse works as a finger, lists what is on Chromium's screen, and taps,
// swipes and types there. Not modal, so several phones can be open at once.
class TouchDialog : public QDialog
{
    Q_OBJECT
public:
    TouchDialog(DeviceManager *manager, const QString &serial, const QString &title, QWidget *parent = nullptr);
    void setTouching(bool on);  // whether the mouse touches the phone

signals:
    void touchingChanged(bool on);

private:
    void touchScreen(QPoint from, QPoint to);
    void input(const QString &shellCommand, const QString &done);
    void markElements();
    // Does it now, or once the current command is done. Only the last one is kept.
    void whenFree(const std::function<void()> &what);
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
    LiveScreen *m_screen;
    QCheckBox *m_live, *m_marks, *m_touching;
    QList<QWidget *> m_keys;  // BACK, HOME and WAKE
    QLabel *m_rate;
    std::function<void()> m_next;  // see whenFree()
};
