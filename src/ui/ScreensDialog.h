#pragma once

#include "../Config.h"
#include "../Device.h"

#include <QDialog>
#include <QList>

class DeviceManager;
class QCheckBox;
class QGridLayout;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class ScreenTile;

// The live screens of several phones next to each other. People choose which ones, and how many at a time.
class ScreensDialog : public QDialog
{
    Q_OBJECT
public:
    ScreensDialog(DeviceManager *manager, const Config::Screens &config, QWidget *parent = nullptr);
    ~ScreensDialog() override;

    // For n phones at a time: the long side of each video, and pictures a second. Many big ones are too much for the computer.
    static QPair<int, int> quality(int n);
    // Columns with which n upright phones are shown the largest.
    static int columnsFor(int n, QSizeF space);

signals:
    void changed(const Config::Screens &config);
    void touchRequested(const QString &serial);  // the TOUCH window

protected:
    void resizeEvent(QResizeEvent *e) override;

private:
    void setDevices(const DeviceList &devices);
    void listPhones();
    void setTicked(bool all);
    void showPage();  // the phones that should be seen now
    void arrange();

    DeviceManager *m_manager;
    Config::Screens m_config;
    DeviceList m_devices;  // online
    int m_page = 0;
    QList<ScreenTile *> m_tiles;
    int m_columns = 0;
    QCheckBox *m_live, *m_touch;
    QSpinBox *m_atOnce;
    QListWidget *m_list;
    QLabel *m_range, *m_empty;
    QPushButton *m_previous, *m_next;
    QWidget *m_area;
    QGridLayout *m_grid;
};
