#include "LiveScreen.h"

#include "../DeviceManager.h"
#include "../ScreenVideo.h"

#include <QTimer>

#include <utility>

static constexpr int kPictureMs = 10;      // from one picture to asking for the next
static constexpr int kNoPictureMs = 2000;  // after it failed
static constexpr int kRetryVideoMs = 3000, kMaxRetryVideoMs = 60000;

LiveScreen::LiveScreen(DeviceManager *manager, const QString &serial, QWidget *parent)
    : PhoneScreen(parent), m_manager(manager), m_serial(serial), m_longSide(ScreenVideo::kLongSide), m_perSecond(ScreenVideo::kPerSecond)
{
    setSwiping(true);
    m_pictureTimer = new QTimer(this);
    m_pictureTimer->setSingleShot(true);
    connect(m_pictureTimer, &QTimer::timeout, this, &LiveScreen::nextPicture);
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        follow();  // the window can have been minimized
        showSpeed();
    });
    timer->start(1000);
}

LiveScreen::~LiveScreen()
{
    delete m_video;
}

void LiveScreen::setLive(bool on)
{
    m_live = on;
    follow();
}

void LiveScreen::setQuality(int longSide, int perSecond)
{
    if (longSide == m_longSide && perSecond == m_perSecond)
        return;
    m_longSide = longSide;
    m_perSecond = perSecond;
    if (m_video) {
        stopVideo();
        follow();
    }
}

void LiveScreen::retrySoon()
{
    m_retryMs = qMin(m_retryMs, 1000);
}

void LiveScreen::aboutToClose()
{
    if (m_video)
        m_video->stop();
}

void LiveScreen::say(const QString &speed)
{
    if (speed == m_speed)
        return;
    m_speed = speed;
    emit speedChanged(speed);
}

void LiveScreen::stopVideo()
{
    delete std::exchange(m_video, nullptr);
    m_plays = false;
}

void LiveScreen::follow()
{
    if (!m_live || window()->isMinimized()) {
        stopVideo();
        m_pictureTimer->stop();
        m_sinceSpeed.invalidate();
        say("Paused");
        return;
    }
    if (m_speed == "Paused")
        say({});
    const bool canPlay = ScreenVideo::isAvailable();
    if (canPlay && !m_video && (m_retryMs == 0 || m_sinceVideo.elapsed() > m_retryMs))
        startVideo();
    if ((!canPlay || m_retryMs > 0) && !m_plays && !m_pictureTimer->isActive())
        nextPicture();
}

void LiveScreen::startVideo()
{
    m_video = new ScreenVideo(m_serial, m_longSide, m_perSecond);
    connect(m_video, &ScreenVideo::pictureReady, this, [this] {
        QSize screen;
        const QImage picture = m_video ? m_video->take(&screen) : QImage();
        if (picture.isNull())
            return;
        m_plays = true;
        m_retryMs = 0;
        m_pictureTimer->stop();
        ++m_pictures;
        setPicture(QPixmap::fromImage(picture), screen);
    });
    connect(m_video, &ScreenVideo::ended, this, [this](const QString &) {
        if (sender() != m_video)
            return;
        stopVideo();
        m_retryMs = qBound(kRetryVideoMs, 2 * m_retryMs, kMaxRetryVideoMs);
        m_sinceVideo.start();
        follow();
    });
    m_video->start();
}

void LiveScreen::showSpeed()
{
    const bool plays = m_video && (m_plays || m_retryMs == 0);
    if (m_sinceSpeed.isValid() && (m_pictures > 0 || plays)) {
        const double n = m_pictures * 1000.0 / qMax<qint64>(1, m_sinceSpeed.elapsed());
        // A video only has new pictures while something moves.
        say(plays ? (screenSize().isEmpty() ? QString("Starting…") : QString("Video, %1 pictures a second").arg(qRound(n)))
                  : QString("%1 pictures a second").arg(n, 0, 'f', 1));
    }
    m_pictures = 0;
    if (m_speed != "Paused")
        m_sinceSpeed.start();
}

void LiveScreen::nextPicture()
{
    if (m_fetching || m_plays || !m_live || window()->isMinimized())
        return;
    m_fetching = true;
    m_manager->pictureAsync(m_serial, this, [this](const QImage &picture, const QString &error) {
        m_fetching = false;
        if (!m_live || m_plays)
            return;
        if (picture.isNull()) {
            say("No picture: " + error);
            m_pictureTimer->start(kNoPictureMs);
            return;
        }
        ++m_pictures;
        setPicture(QPixmap::fromImage(picture));
        m_pictureTimer->start(kPictureMs);
    });
}

LiveScreen::Gesture LiveScreen::gesture(QPoint from, QPoint to) const
{
    Gesture g;
    const auto d = m_manager->get(m_serial);
    if (!d || !d->page.known || !d->page.foreground) {
        g.shell = Touch::pointerCommand(from, to);
        g.done = from == to ? QString("Tapped at %1, %2.").arg(from.x()).arg(from.y()) : QString("Swiped.");
        return g;
    }
    const QPoint way = to - from;
    if (from == to) {
        g.command = "tap";
        g.params = {{"x", QString::number(from.x())}, {"y", QString::number(from.y())}};
    } else if (qAbs(way.x()) > qAbs(way.y())) {
        g.problem = "In Chromium, swipes only go up and down.";
    } else {
        g.command = "swipe";
        g.params = {{"direction", way.y() < 0 ? "up" : "down"}};
    }
    return g;
}

QPoint LiveScreen::wheelEnd(QPoint from, int up) const
{
    const int height = screenSize().height(), way = up > 0 ? height / 4 : -height / 4;
    return {from.x(), qBound(1, from.y() + way, height - 2)};
}
