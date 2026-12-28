#include "ScreenVideo.h"

#include "Adb.h"

#include <QElapsedTimer>
#include <QMutexLocker>
#include <QProcess>
#include <QRegularExpression>

#ifdef ANT_VIDEO
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
}
#endif

static constexpr int kBitRate = 8000000, kMinBitRate = 2000000;  // for the largest video, and for small ones
static constexpr int kSeconds = 180;          // older Androids can't record for longer at once
static constexpr int kQuietMs = 15;           // then the last picture is complete
static constexpr int kSizeMs = 6000;          // until the phone tells its size
static constexpr int kStartMs = 2500;         // from there to the first picture. Usually it takes 0.3 s
static constexpr int kSilent = 3;             // times in a row, then it has failed
// Tells when the phone is turned. The first line is there at once.
static const QString kSizeCommand = "while dumpsys window displays | grep -m1 -o 'cur=[0-9]*x[0-9]*'; do sleep 1; done";

ScreenVideo::ScreenVideo(const QString &serial, int longSide, int perSecond, QObject *parent)
    : QThread(parent), m_serial(serial), m_longSide(longSide), m_perSecond(qMax(1, perSecond))
{
}

ScreenVideo::~ScreenVideo()
{
    m_stop = true;
    wait();
}

QSize ScreenVideo::videoSize(QSize s, int longSide)
{
    const double scale = qMin(1.0, double(longSide) / qMax(1, qMax(s.width(), s.height())));
    // Encoders want whole blocks.
    const auto side = [&](int n) { return qMax(16, qRound(n * scale / 16) * 16); };
    return {side(s.width()), side(s.height())};
}

QImage ScreenVideo::take(QSize *screen)
{
    QMutexLocker l(&m_lock);
    *screen = m_screen;
    return std::exchange(m_picture, QImage());
}

void ScreenVideo::show(const QImage &picture, QSize screen)
{
    bool tell;
    {
        QMutexLocker l(&m_lock);
        tell = m_picture.isNull();  // otherwise it still has to take the last one
        m_picture = picture;
        m_screen = screen;
    }
    m_shown = true;
    if (tell)
        emit pictureReady();
}

void ScreenVideo::run()
{
    QString error;
    int silent = 0;
    while (!m_stop) {
        const End end = play(&error);
        // Now and then a phone sends nothing, mostly while another recording of it starts. The next try works.
        silent = end == End::Silent ? silent + 1 : 0;
        if (end == End::Failed || silent == kSilent)
            break;
        error.clear();
    }
    if (!m_stop)
        emit ended(error);
}

#ifndef ANT_VIDEO

bool ScreenVideo::isAvailable() { return false; }

ScreenVideo::End ScreenVideo::play(QString *error)
{
    *error = "Ant Manager was built without video";
    return End::Failed;
}

#else

bool ScreenVideo::isAvailable()
{
    static const bool found = avcodec_find_decoder(AV_CODEC_ID_H264);
    return found;
}

// One row of a picture, from YUV to RGB. The factors are in 1/1024.
struct Colors { int black, y, rv, gu, gv, bu; };
#if defined(__x86_64__) && defined(__gnu_linux__) && !defined(__SANITIZE_ADDRESS__)
__attribute__((target_clones("avx2", "default")))  // several times as fast, where the processor can
#endif
static void toRgb(const uint8_t *__restrict y, const int *__restrict u, const int *__restrict v, quint32 *__restrict out, int width, const Colors &colors)
{
    const Colors c = colors;
    for (int x = 0; x < width; ++x) {
        const int l = (y[x] - c.black) * c.y + 512;
        int r = (l + c.rv * v[x]) >> 10, g = (l - c.gu * u[x] - c.gv * v[x]) >> 10, b = (l + c.bu * u[x]) >> 10;
        r = r < 0 ? 0 : r;
        g = g < 0 ? 0 : g;
        b = b < 0 ? 0 : b;
        r = r > 255 ? 255 : r;
        g = g > 255 ? 255 : g;
        b = b > 255 ? 255 : b;
        out[x] = 0xff000000u | quint32(r) << 16 | quint32(g) << 8 | quint32(b);
    }
}

// Puts together the pictures of a video as it arrives.
class Decoder
{
public:
    explicit Decoder(int threads)
    {
        const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_H264);
        m_context = avcodec_alloc_context3(codec);
        m_context->flags |= AV_CODEC_FLAG_LOW_DELAY;
        m_context->thread_type = FF_THREAD_SLICE;  // threads for whole pictures would delay them
        m_context->thread_count = threads;
        m_ok = avcodec_open2(m_context, codec, nullptr) == 0;
        m_parser = av_parser_init(AV_CODEC_ID_H264);
        m_packet = av_packet_alloc();
        m_frame = av_frame_alloc();
        m_next = av_frame_alloc();
        av_log_set_level(AV_LOG_QUIET);
    }
    ~Decoder()
    {
        av_frame_free(&m_next);
        av_frame_free(&m_frame);
        av_packet_free(&m_packet);
        av_parser_close(m_parser);
        avcodec_free_context(&m_context);
    }
    Decoder(const Decoder &) = delete;
    Decoder &operator=(const Decoder &) = delete;

    bool isOk() const { return m_ok; }
    void add(QByteArray data)
    {
        const qsizetype size = data.size();
        data.append(AV_INPUT_BUFFER_PADDING_SIZE, '\0');
        const auto *p = reinterpret_cast<const uint8_t *>(data.constData());
        for (qsizetype left = size; left > 0;) {
            uint8_t *out = nullptr;
            int length = 0;
            const int used = av_parser_parse2(m_parser, m_context, &out, &length, p, int(left), AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
            if (used < 0)
                break;
            p += used;
            left -= used;
            if (length > 0)
                decode(out, length);
        }
        m_open = true;
    }
    // Nothing more came, so what is there is a whole picture. It would otherwise only be shown together
    // with the next one, which can take long if nothing moves.
    void complete()
    {
        if (!m_open)
            return;
        add(QByteArray("\0\0\0\1\x09\xf0", 6));  // it starts a new picture, without having anything in it
        m_open = false;
    }
    bool hasPicture() const { return m_new; }
    // The newest one.
    QImage picture()
    {
        m_new = false;
        const AVFrame *f = m_frame;
        if (f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P)
            return {};
        QImage image(f->width, f->height, QImage::Format_RGB32);
        if (image.isNull())
            return {};
        const bool full = f->format == AV_PIX_FMT_YUVJ420P || f->color_range == AVCOL_RANGE_JPEG;
        const bool hd = f->colorspace == AVCOL_SPC_BT709;
        const double y = full ? 1 : 255.0 / 219, c = full ? 1 : 255.0 / 224;
        const Colors colors{full ? 0 : 16, int(1024 * y), int(1024 * c * (hd ? 1.5748 : 1.402)), int(1024 * c * (hd ? 0.1873 : 0.3441)),
                            int(1024 * c * (hd ? 0.4681 : 0.7141)), int(1024 * c * (hd ? 1.8556 : 1.772))};
        QList<int> u(f->width + 1), v(f->width + 1);  // each value is for two pixels
        for (int row = 0; row < f->height; ++row) {
            const uint8_t *py = f->data[0] + qptrdiff(row) * f->linesize[0];
            const uint8_t *pu = f->data[1] + qptrdiff(row / 2) * f->linesize[1], *pv = f->data[2] + qptrdiff(row / 2) * f->linesize[2];
            int *us = u.data(), *vs = v.data();
            for (int x = 0; row % 2 == 0 && x < (f->width + 1) / 2; ++x) {
                us[2 * x] = us[2 * x + 1] = pu[x] - 128;
                vs[2 * x] = vs[2 * x + 1] = pv[x] - 128;
            }
            toRgb(py, us, vs, reinterpret_cast<quint32 *>(image.scanLine(row)), f->width, colors);
        }
        return image;
    }

private:
    void decode(uint8_t *data, int size)
    {
        m_packet->data = data;
        m_packet->size = size;
        if (avcodec_send_packet(m_context, m_packet) < 0)
            return;  // broken. It recovers with the next whole picture
        while (avcodec_receive_frame(m_context, m_next) == 0) {
            std::swap(m_frame, m_next);
            m_new = true;
        }
    }

    AVCodecContext *m_context;
    AVCodecParserContext *m_parser;
    AVPacket *m_packet;
    AVFrame *m_frame, *m_next;
    bool m_ok = false, m_new = false, m_open = false;
};

ScreenVideo::End ScreenVideo::play(QString *error)
{
    const auto sizeIn = [](const QByteArray &text) {
        static const QRegularExpression rx("cur=(\\d+)x(\\d+)\\s");
        QSize size;
        for (auto it = rx.globalMatch(QString::fromLatin1(text)); it.hasNext();) {
            const auto m = it.next();
            size = {m.captured(1).toInt(), m.captured(2).toInt()};
        }
        return size;
    };
    const auto stop = [](QProcess &p) {
        p.kill();
        p.waitForFinished(1000);
    };
    QElapsedTimer started;
    started.start();
    QProcess turned;
    turned.start(Adb::path(), {"-s", m_serial, "shell", kSizeCommand});
    QByteArray text;
    QSize screen;
    while (!m_stop && screen.isEmpty() && turned.state() != QProcess::NotRunning && started.elapsed() < kSizeMs) {
        turned.waitForReadyRead(50);
        text += turned.readAllStandardOutput();
        screen = sizeIn(text);
    }
    if (m_stop || screen.isEmpty()) {
        stop(turned);
        *error = "the phone doesn't tell the size of its screen";
        return m_stop ? End::Stopped : End::Failed;
    }

    const QSize size = videoSize(screen, m_longSide);
    const double part = double(m_longSide) / kLongSide;
    const int bitRate = qMax(kMinBitRate, int(kBitRate * part * part)), frameMs = 1000 / m_perSecond;
    QProcess video;
    video.start(Adb::path(), {"-s", m_serial, "exec-out",
                              QString("screenrecord --output-format=h264 --size %1x%2 --bit-rate %3 --time-limit %4 -")
                                  .arg(size.width()).arg(size.height()).arg(bitRate).arg(kSeconds)});
    Decoder decoder(m_longSide < kLongSide ? 1 : 2);  // with several videos, the processor has enough to do
    QElapsedTimer clock, quiet;
    clock.start();
    quiet.start();
    qint64 next = 0;  // when the next picture may be shown
    started.restart();
    bool any = false;
    End end = End::Again;
    while (!m_stop) {
        const int wait = decoder.hasPicture() ? int(qBound(qint64(1), next - clock.elapsed(), qint64(kQuietMs))) : kQuietMs;
        const bool more = video.waitForReadyRead(wait);
        const QByteArray data = video.readAllStandardOutput();
        if (!data.isEmpty()) {
            decoder.add(data);
            quiet.restart();
        } else if (quiet.elapsed() >= kQuietMs) {
            decoder.complete();
        }
        if (decoder.hasPicture() && clock.elapsed() >= next) {
            next = qMax(next + frameMs, clock.elapsed() - frameMs);
            const QImage picture = decoder.picture();
            if (!picture.isNull()) {
                any = true;
                show(picture, screen);
            }
        }
        if (!any && started.elapsed() > kStartMs)
            break;
        if (!more && data.isEmpty() && video.state() == QProcess::NotRunning)
            break;
        turned.waitForReadyRead(0);
        const QSize now = sizeIn(turned.readAllStandardOutput());
        if (!now.isEmpty() && now != screen)
            break;  // the video would go on with the old size, and the picture lying in it
    }
    if (!any && !m_stop) {
        *error = decoder.isOk() ? "the phone sent no video" : "the video can't be read";
        end = decoder.isOk() && video.state() != QProcess::NotRunning ? End::Silent : End::Failed;
    }
    stop(video);
    stop(turned);
    return end;
}

#endif
