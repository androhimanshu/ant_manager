#pragma once

#include "../Touch.h"
#include "ScreenPicker.h"

#include <QElapsedTimer>

class QTimer;
class ScreenVideo;

// The screen of one phone, shown all the time while it is on: as a video, or as pictures one by one if this computer can't do
// video, or the phone can't at the moment, such as with its screen off.
class LiveScreen : public PhoneScreen
{
    Q_OBJECT
public:
    LiveScreen(DeviceManager *manager, const QString &serial, QWidget *parent = nullptr);
    ~LiveScreen() override;
    void setLive(bool on);  // off at first. It also stops while the window is minimized
    // longSide: of the video, in pixels. Restarts it.
    void setQuality(int longSide, int perSecond);
    void retrySoon();     // the phone may be able to send video again
    void aboutToClose();  // stops the video without waiting, so that several can stop at the same time
    QString speed() const { return m_speed; }

    // What moving a finger there means: a touch command while Chromium is in front, otherwise one for Android's shell.
    struct Gesture {
        QString command;
        Touch::Params params;
        QString shell, done;  // done: what to say then
        QString problem;      // it can't be done
    };
    Gesture gesture(QPoint from, QPoint to) const;
    QPoint wheelEnd(QPoint from, int up) const;  // as if a finger moved the page

signals:
    void speedChanged(const QString &text);

private:
    void follow();  // starts or stops it, as it should be now
    void startVideo();
    void stopVideo();
    void showSpeed();
    void nextPicture();
    void say(const QString &speed);

    DeviceManager *m_manager;
    QString m_serial, m_speed;
    bool m_live = false;
    int m_longSide, m_perSecond;
    QTimer *m_pictureTimer;
    ScreenVideo *m_video = nullptr;  // while it plays, or is tried again
    bool m_plays = false;            // it has sent something
    int m_retryMs = 0;               // after how long to try it again. It gets longer each time
    QElapsedTimer m_sinceVideo;      // failed
    int m_pictures = 0;              // since the speed was last shown
    QElapsedTimer m_sinceSpeed;
    bool m_fetching = false;
};
