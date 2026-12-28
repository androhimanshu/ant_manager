#pragma once

#include <QImage>
#include <QMutex>
#include <QSize>
#include <QThread>

#include <atomic>

// The phone's screen as a video, from Android's own screenrecord. Needs FFmpeg's libavcodec
// when Ant Manager is built. Without it, isAvailable() is false.
class ScreenVideo : public QThread
{
    Q_OBJECT
public:
    explicit ScreenVideo(const QString &serial, QObject *parent = nullptr);
    ~ScreenVideo() override;  // waits until it has stopped

    static bool isAvailable();
    // The size of the video for a screen of this size.
    static QSize videoSize(QSize screen);

    // The newest picture. Empty if it was taken before. screen: the phone's size as it is held now,
    // as the video can be smaller.
    QImage take(QSize *screen);

signals:
    void pictureReady();
    // It has ended by itself. error: why there never was a picture, otherwise empty.
    void ended(const QString &error);

protected:
    void run() override;

private:
    enum class End { Stopped, Again, Failed };
    End play(QString *error);  // until it ends, or the phone is turned
    void show(const QImage &picture, QSize screen);

    QString m_serial;
    std::atomic<bool> m_stop{false};
    bool m_shown = false;  // there was a picture
    QMutex m_lock;
    QImage m_picture;
    QSize m_screen;
};
