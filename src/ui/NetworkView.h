#pragma once

#include "../Device.h"

#include <QHash>
#include <QScrollArea>

class PhoneModule;
class QTimer;

// Network map: this computer in the centre, phones wired to it on both sides.
// A wire is red while its phone is in airplane mode and green otherwise.
// While a command runs, the wire becomes arrows moving towards the phone.
class NetworkView : public QScrollArea
{
    Q_OBJECT
public:
    explicit NetworkView(QWidget *parent = nullptr);
    void setDevices(const DeviceList &devices);

signals:
    void actionRequested(const QString &serial, const QString &action);
    void ipCheckRequested(const QString &serial);
    void touchRequested(const QString &serial);
    void loopRequested(const QString &serial, const QPoint &menuPosition);
    void loopStopRequested(const QString &serial);
    void personDone(const QString &serial);

protected:
    void resizeEvent(QResizeEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void relayout();
    void paintMap();
    QRegion wireRegion() const;
    QRectF laptopRect() const;
    void paintLaptop(class QPainter &p, const QRectF &r) const;

    QWidget *m_canvas;
    QTimer *m_flow;                    // moves the arrows on busy wires
    qreal m_shift = 0;                 // arrow position on busy wires
    qreal m_waitingShift = 0;          // pulse position on waiting wires
    QHash<QString, PhoneModule *> m_modules;
    QList<PhoneModule *> m_side[2];    // left, right; phones keep their side
    int m_cols = 1;
    int m_online = 0, m_airplane = 0;
};
