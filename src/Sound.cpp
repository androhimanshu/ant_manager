#include "Sound.h"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <cmath>
#include <cstdio>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {

constexpr int kRate = 44100;

struct Player {
    QString program;
    QStringList args;
};

const Player &player()
{
    static const Player p = [] {
        const std::pair<const char *, QStringList> options[] = {
            {"pw-play", {}}, {"paplay", {}}, {"aplay", {"-q"}}};
        for (const auto &[name, args] : options) {
            const QString path = QStandardPaths::findExecutable(name);
            if (!path.isEmpty())
                return Player{path, args};
        }
        return Player{};
    }();
    return p;
}

// (frequency Hz, duration ms); frequency 0 = silence
QByteArray synth(const std::vector<std::pair<double, int>> &notes, double volume = 0.45)
{
    QByteArray pcm;
    QDataStream out(&pcm, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    for (const auto &[freq, ms] : notes) {
        const int n = kRate * ms / 1000;
        const double attack = kRate * 0.006, release = kRate * 0.03;
        for (int i = 0; i < n; ++i) {
            const double env = std::min(1.0, i / attack) * std::min(1.0, (n - i) / release);
            double s = 0;
            if (freq > 0) {
                s = std::sin(2 * M_PI * freq * i / kRate) + 0.25 * std::sin(4 * M_PI * freq * i / kRate);
                s /= 1.25;
            }
            out << qint16(32767 * volume * env * s);
        }
    }
    QByteArray wav;
    QDataStream w(&wav, QIODevice::WriteOnly);
    w.setByteOrder(QDataStream::LittleEndian);
    w.writeRawData("RIFF", 4);
    w << quint32(36 + pcm.size());
    w.writeRawData("WAVEfmt ", 8);
    w << quint32(16) << quint16(1) << quint16(1) << quint32(kRate) << quint32(kRate * 2)
      << quint16(2) << quint16(16);
    w.writeRawData("data", 4);
    w << quint32(pcm.size());
    wav += pcm;
    return wav;
}

QString soundFile(const char *name)
{
    const QString dir = QDir::tempPath() + QString("/ant_manager_%1").arg(getuid());
    const QString path = dir + '/' + name + ".wav";
    if (!QFile::exists(path)) {
        QDir().mkpath(dir);
        const bool ok = qstrcmp(name, "success") == 0;
        const QByteArray data = ok ? synth({{880, 90}, {0, 25}, {1320, 140}})
                                   : synth({{330, 160}, {0, 60}, {247, 260}});
        QFile f(path);
        if (f.open(QIODevice::WriteOnly))
            f.write(data);
    }
    return path;
}

void play(const char *name)
{
    const Player &p = player();
    if (p.program.isEmpty()) {
        std::fputs("\a", stdout);
        std::fflush(stdout);
        return;
    }
    QProcess::startDetached(p.program, p.args + QStringList{soundFile(name)});
}

} // namespace

namespace Sound {
bool available() { return !player().program.isEmpty(); }
void success() { play("success"); }
void failure() { play("failure"); }
} // namespace Sound
