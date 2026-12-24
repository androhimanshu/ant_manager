#pragma once

#include "../Device.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QListWidget;
class QPushButton;
class QSpinBox;

// Chooses a saved loop and the phones to run it on.
class RunLoopDialog : public QDialog
{
    Q_OBJECT
public:
    // lastLoop is selected if it still exists.
    RunLoopDialog(const DeviceList &devices, const QString &lastLoop, QWidget *parent = nullptr);

    QString loop() const;
    int rounds() const;       // -1 = as saved in the loop
    QStringList serials() const;

private:
    void updateStart();

    QComboBox *m_loop;
    QCheckBox *m_ownRounds, *m_forever;
    QSpinBox *m_rounds;
    QListWidget *m_phones;
    QPushButton *m_start;
};
