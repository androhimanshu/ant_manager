#pragma once

#include <QDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QPixmap>
#include <QWidget>

class DeviceManager;
class QLabel;
class QListWidget;
class QPushButton;

// The phone's screen, with what can be tapped on it marked. Coordinates are the phone's pixels.
class PhoneScreen : public QWidget
{
    Q_OBJECT
public:
    explicit PhoneScreen(QWidget *parent = nullptr);
    void setPicture(const QPixmap &picture);
    void setElements(const QJsonArray &elements);  // only those that are on the screen
    void setChosen(int element, QPoint point);     // element: -1 = just a point. A null point = nothing
    QPoint toPhone(QPointF p) const;               // (-1, -1) outside the picture
    QRectF toWidget(const QRect &r) const;

signals:
    void clicked(int element, QPoint point);
    void doubleClicked();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    QRectF shown() const;  // where the picture is
    int elementAt(QPoint p) const;

    QPixmap m_picture;
    QList<QList<QRect>> m_areas;  // of each element
    QStringList m_names;
    int m_hovered = -1, m_chosen = -1;
    QPoint m_point;
};

// Shows the phone's screen to choose something on it by clicking.
class ScreenPicker : public QDialog
{
    Q_OBJECT
public:
    enum Want {
        Element,  // by its text, or a point if it has none
        Point,    // coordinates
        Text,     // any text on the page, also what can't be tapped
    };
    ScreenPicker(DeviceManager *manager, const QString &serial, Want want, QWidget *parent = nullptr);

    QString text() const { return m_text; }        // empty = tap the point instead
    QPoint point() const { return m_point; }
    bool isElement() const { return m_isElement; }  // point() is the middle of an element with this text

private:
    void read();
    void showElements(const QJsonArray &elements);
    void choose(const QString &text, QPoint point, bool isElement);
    void chooseAt(int element, QPoint point);
    void say(const QString &text, bool problem = false);

    DeviceManager *m_manager;
    QString m_serial;
    Want m_want;
    QString m_text;
    QPoint m_point;
    bool m_isElement = false;
    int m_asked = 0;  // to ignore answers about an earlier click
    QJsonArray m_visible;
    PhoneScreen *m_screen;
    QListWidget *m_list;
    QLabel *m_status;
    QPushButton *m_again, *m_ok;
};
