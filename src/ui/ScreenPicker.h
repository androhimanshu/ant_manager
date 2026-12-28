#pragma once

#include <QDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QPixmap>
#include <QWidget>

class DeviceManager;
class PhoneChooser;
class QLabel;
class QListWidget;
class QPushButton;

// The phone's screen, with what can be tapped on it marked. Coordinates are the phone's pixels.
class PhoneScreen : public QWidget
{
    Q_OBJECT
public:
    explicit PhoneScreen(QWidget *parent = nullptr);
    // screen: the phone's size, if the picture is smaller.
    void setPicture(const QPixmap &picture, QSize screen = {});
    QSize screenSize() const { return m_size; }
    void setElements(const QJsonArray &elements);  // only those that are on the screen
    void setDrawing(bool on) { m_canDraw = on; }
    void setSwiping(bool on) { m_canSwipe = on; }  // dragging swipes on the phone
    void setTouching(bool on);                     // off: the mouse does nothing
    void setFrame(const QRect &area);              // chosen instead of an element
    void setChosen(int element, QPoint point);     // element: -1 = just a point. A null point = nothing
    QPoint toPhone(QPointF p) const;               // (-1, -1) outside the picture
    QRectF toWidget(const QRect &r) const;

signals:
    void clicked(int element, QPoint point);
    void doubleClicked();
    void drawn(QRect area);  // a frame, with the mouse
    void swiped(QPoint from, QPoint to);
    void wheeled(QPoint point, int up);  // up: below 0 = down. Only with setSwiping()

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    QPointF inside(QPointF p) const;  // the nearest point in the picture
    QRectF shown() const;  // where the picture is
    int elementAt(QPoint p) const;

    QPixmap m_picture;
    QSize m_size;  // of the phone's screen
    QList<QList<QRect>> m_areas;  // of each element
    QStringList m_names;
    int m_hovered = -1, m_chosen = -1;
    QPoint m_point;
    bool m_canDraw = false, m_canSwipe = false, m_canTouch = true, m_pressed = false, m_drawing = false, m_swiping = false;
    QPointF m_start, m_end;  // m_end: while swiping
    QRect m_frame;
};

// Shows the phone's screen to choose something on it by clicking.
class ScreenPicker : public QDialog
{
    Q_OBJECT
public:
    enum Want {
        Element,  // by its text, or its id or area if it has none. Elsewhere a point
        Id,       // an element with or without a text, by its id
        Area,     // an element with or without a text, or a frame that is drawn
        Point,    // coordinates
        Text,     // any text on the page, also what can't be tapped
    };
    ScreenPicker(DeviceManager *manager, const QString &serial, Want want, QWidget *parent = nullptr);

    QString serial() const { return m_serial; }     // the phone that it was chosen on
    QString text() const { return m_text; }        // empty = tap the point instead
    QPoint point() const { return m_point; }
    QRect area() const { return m_area; }           // valid = tap anywhere in it
    QString kind() const { return m_kind; }         // of the element there, empty for a frame
    QString id() const { return m_id; }             // set = tap the element with this id
    QString label() const { return m_label; }       // what this element is, such as: button "Send"
    bool isElement() const { return m_isElement; }  // point() is the middle of an element with this text

private:
    void setPhone(const QString &serial);
    void read();
    void showElements(const QJsonArray &elements);
    void choose(const QString &text, QPoint point, bool isElement);
    void chooseAt(int element, QPoint point);
    void chooseArea(const QRect &area, const QString &kind, const QString &name);
    void chooseId(const QJsonObject &element);
    void chooseElement(const QJsonObject &element);
    void say(const QString &text, bool problem = false);

    DeviceManager *m_manager;
    QString m_serial;
    Want m_want;
    QString m_text;
    QPoint m_point;
    QRect m_area;
    QString m_kind, m_id, m_label;
    bool m_isElement = false;
    int m_asked = 0;  // to ignore answers about an earlier click
    int m_reading = 0;  // or about the phone that was chosen before
    QJsonArray m_visible;
    PhoneScreen *m_screen;
    QListWidget *m_list;
    QLabel *m_status;
    QPushButton *m_again, *m_ok;
};
