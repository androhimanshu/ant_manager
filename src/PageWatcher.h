#pragma once

#include "Device.h"

#include <QHash>
#include <QObject>

class DeviceManager;

// Follows which page Chromium shows on every online phone. Chromium's
// PageReporter sends the current page, and then every change, through a local
// socket that is reached with `adb forward`. So changes arrive at once, and
// nothing has to be asked again and again.
//
// Lives on the GUI thread and never blocks it.
class PageWatcher : public QObject
{
    Q_OBJECT
public:
    explicit PageWatcher(DeviceManager *manager, QObject *parent = nullptr);
    ~PageWatcher() override;

private:
    struct Link;
    void setDevices(const DeviceList &devices);
    void findPort(Link *link);
    void addForward(Link *link);
    void connectTo(Link *link);
    void retryLater(Link *link);
    void onLine(Link *link, const QByteArray &line);

    DeviceManager *m_manager;
    QHash<QString, Link *> m_links;
};
