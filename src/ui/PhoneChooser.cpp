#include "PhoneChooser.h"

#include "../DeviceManager.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>

PhoneChooser::PhoneChooser(DeviceManager *manager, const QString &serial, QWidget *parent)
    : QWidget(parent), m_wanted(serial), m_last(serial), m_list(new QComboBox)
{
    auto *lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(10);
    lay->addWidget(new QLabel("Phone"));
    m_list->setMinimumWidth(300);
    m_list->setPlaceholderText("Choose a phone");
    lay->addWidget(m_list);
    lay->addStretch();
    setDevices(manager->snapshot());
    connect(manager, &DeviceManager::devicesChanged, this, &PhoneChooser::setDevices);
    connect(m_list, &QComboBox::currentIndexChanged, this, [this] {
        m_wanted = m_last = this->serial();
        emit chosen(m_last);
    });
}

QString PhoneChooser::serial() const { return m_list->currentData().toString(); }

QString PhoneChooser::nameOf(const Device &d, const DeviceList &all)
{
    int same = 0;
    for (const Device &other : all)
        same += other.online() && other.title() == d.title();
    return same > 1 ? d.title() + "  (" + d.serial + ')' : d.title();
}

void PhoneChooser::setDevices(const DeviceList &devices)
{
    QStringList names, serials, now;
    for (const Device &d : devices)
        if (d.online()) {
            names << nameOf(d, devices);
            serials << d.serial;
        }
    for (int i = 0; i < m_list->count(); ++i)
        now << m_list->itemText(i) + '\n' + m_list->itemData(i).toString();
    QStringList then;
    for (int i = 0; i < names.size(); ++i)
        then << names[i] + '\n' + serials[i];
    if (then == now)
        return;
    {
        const QSignalBlocker b(m_list);
        m_list->clear();
        for (int i = 0; i < names.size(); ++i)
            m_list->addItem(names[i], serials[i]);
        m_list->setCurrentIndex(m_list->findData(m_wanted));
    }
    if (serial() != m_last) {
        m_last = serial();
        emit chosen(m_last);
    }
}
