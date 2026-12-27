#pragma once

#include "../Device.h"

#include <QWidget>

class DeviceManager;
class QComboBox;

// "Phone" and a list of the phones that are online. Two of the same model have their serial number too.
class PhoneChooser : public QWidget
{
    Q_OBJECT
public:
    PhoneChooser(DeviceManager *manager, const QString &serial, QWidget *parent = nullptr);
    QString serial() const;  // empty = the chosen phone is gone. It is chosen again once it is back

    static QString nameOf(const Device &d, const DeviceList &all);

signals:
    void chosen(const QString &serial);

private:
    void setDevices(const DeviceList &devices);

    QString m_wanted, m_last;
    QComboBox *m_list;
};
