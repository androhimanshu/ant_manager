#include "Sound.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <cstdio>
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

struct Note {
    double freq;  // Hz, 0 = silence
    int ms;
};

// bright adds overtones, which make a sound stand out more.
QByteArray synth(const std::vector<Note> &notes, double volume = 0.45, bool bright = false)
{
    QByteArray pcm;
    QDataStream out(&pcm, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    for (const auto &[freq, ms] : notes) {
        const int n = kRate * ms / 1000;
        const double attack = kRate * 0.006, release = kRate * 0.03;
        for (int i = 0; i < n; ++i) {
            const double env = std::min(1.0, i / attack) * std::min(1.0, (n - i) / release);
            const double x = 2 * M_PI * freq * i / kRate;
            double s = 0;
            if (freq > 0 && bright)
                s = (std::sin(x) + 0.4 * std::sin(2 * x) + 0.33 * std::sin(3 * x) + 0.15 * std::sin(5 * x)) / 1.6;
            else if (freq > 0)
                s = (std::sin(x) + 0.25 * std::sin(2 * x)) / 1.25;
            out << qint16(32767 * std::clamp(volume * env * s, -1.0, 1.0));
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

QByteArray create(const QString &id)
{
    if (id == "rise")
        return synth({{880, 90}, {0, 25}, {1320, 140}});
    if (id == "chime")
        return synth({{784, 110}, {0, 15}, {988, 110}, {0, 15}, {1175, 110}, {0, 15}, {1568, 260}});
    if (id == "ping")
        return synth({{1568, 160}});
    if (id == "double")
        return synth({{1047, 80}, {0, 70}, {1047, 80}}, 0.5);
    if (id == "alert")  // two quick falls and a longer last tone
        return synth({{1245, 75}, {0, 20}, {932, 75}, {0, 35}, {1245, 75}, {0, 20}, {932, 75}, {0, 35}, {698, 240}}, 0.65, true);
    if (id == "alarm") {
        std::vector<Note> notes;
        for (int i = 0; i < 5; ++i)
            for (const Note &n : {Note{1480, 110}, Note{1109, 110}})
                notes.push_back(n);
        return synth(notes, 0.7, true);
    }
    return synth({{330, 160}, {0, 60}, {247, 260}});  // buzz
}

// The number changes when a built-in sound does, so that old files aren't used.
QString builtInFile(const QString &id)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/ant_manager/sounds-2";
    const QString path = dir + '/' + id + ".wav";
    if (!QFile::exists(path)) {
        QDir().mkpath(dir);
        QSaveFile f(path);  // another thread may be playing it
        if (f.open(QIODevice::WriteOnly)) {
            f.write(create(id));
            f.commit();
        }
    }
    return path;
}

bool isBuiltIn(const QString &sound)
{
    for (const Sound::BuiltIn &b : Sound::builtIns())
        if (sound == b.id)
            return true;
    return false;
}

QMutex settingsLock;  // loops play sounds on their own threads
QHash<QString, QString> chosen;
int chosenVolume = 100;

QMutex claimLock;
quint64 currentClaim = 0, lastClaim = 0;
int currentPriority = 0;

constexpr int kGatherMs = 80;       // sounds this close together count as simultaneous
constexpr int kMaxPlayMs = 60'000;  // so that a long file or a stuck player doesn't block others

void start(quint64 claim, const QString &sound, int volume)
{
    QString program, error;
    QStringList args;
    if (!Sound::command(sound, volume, &program, &args, &error)) {
        std::fputs("\a", stdout);
        std::fflush(stdout);
        Sound::release(claim);
        return;
    }
    auto *p = new QProcess(qApp);
    p->setStandardOutputFile(QProcess::nullDevice());
    p->setStandardErrorFile(QProcess::nullDevice());
    auto end = [p, claim] {
        Sound::release(claim);
        p->deleteLater();
    };
    QObject::connect(p, &QProcess::finished, p, end);
    QObject::connect(p, &QProcess::errorOccurred, p, [end](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            end();
    });
    auto *watch = new QTimer(p);
    QObject::connect(watch, &QTimer::timeout, p, [p, claim, age = QElapsedTimer()]() mutable {
        if (!age.isValid())
            age.start();
        if (!Sound::holds(claim) || age.elapsed() > kMaxPlayMs)
            p->kill();
    });
    watch->start(20);
    p->start(program, args);
}

} // namespace

namespace Sound {

const QList<BuiltIn> &builtIns()
{
    static const QList<BuiltIn> list = {
        {"rise", "Rise"},   {"chime", "Chime"}, {"ping", "Ping"},     {"double", "Double beep"},
        {"alert", "Alert"}, {"alarm", "Alarm"}, {"buzz", "Low buzz"},
    };
    return list;
}

const QList<EventInfo> &events()
{
    static const QList<EventInfo> list = {
        {ActionOk, "action_ok", "Airplane mode changed", "rise", 2},
        {ActionFailed, "action_failed", "Airplane mode failed", "alert", 6},
        {LoopOk, "loop_ok", "Loop finished", "chime", 4},
        {LoopFailed, "loop_failed", "Loop failed", "alarm", 7},
        {PersonNeeded, "person_needed", "CAPTCHA needs a person", "double", 8},
        {PhoneFound, "phone_found", "Phone connected", "none", 1},
        {PhoneLost, "phone_lost", "Phone disconnected", "none", 5},
    };
    return list;
}

void configure(const QHash<QString, QString> &sounds, int volume)
{
    QMutexLocker l(&settingsLock);
    chosen = sounds;
    chosenVolume = qBound(0, volume, 100);
}

QString name(const QString &sound)
{
    if (sound == "none")
        return "None";
    for (const BuiltIn &b : builtIns())
        if (sound == b.id)
            return b.name;
    return QFileInfo(sound).fileName();
}

QString problem(const QString &sound)
{
    if (sound == "none" || isBuiltIn(sound))
        return {};
    if (!sound.startsWith('/'))
        return "there is no sound named \"" + sound.left(60) + "\"";
    const QFileInfo f(sound);
    return f.isFile() && f.isReadable() ? QString() : "the sound file " + f.fileName().left(100) + " can't be read";
}

bool command(const QString &sound, int volume, QString *program, QStringList *args, QString *error)
{
    *error = problem(sound);
    if (!error->isEmpty())
        return false;
    const Player &p = player();
    if (p.program.isEmpty()) {
        *error = "no sound player is installed";
        return false;
    }
    if (volume < 0) {
        QMutexLocker l(&settingsLock);
        volume = chosenVolume;
    }
    *program = p.program;
    *args = p.args;
    // aplay has no volume.
    if (volume < 100 && p.program.endsWith("/pw-play"))
        *args << "--volume=" + QString::number(volume / 100.0);
    else if (volume < 100 && p.program.endsWith("/paplay"))
        *args << "--volume=" + QString::number(65536 * volume / 100);
    *args << (isBuiltIn(sound) ? builtInFile(sound) : sound);
    return true;
}

quint64 claim(int priority)
{
    QMutexLocker l(&claimLock);
    if (currentClaim && priority <= currentPriority)
        return 0;
    currentPriority = priority;
    return currentClaim = ++lastClaim;
}

bool holds(quint64 claim)
{
    QMutexLocker l(&claimLock);
    return claim == currentClaim;
}

void release(quint64 claim)
{
    QMutexLocker l(&claimLock);
    if (claim == currentClaim)
        currentClaim = 0;
}

void preview(const QString &sound, int volume)
{
    quint64 id;
    {
        QMutexLocker l(&claimLock);
        currentPriority = 0;
        id = currentClaim = ++lastClaim;
    }
    start(id, sound, volume);
}

void play(Event event)
{
    for (const EventInfo &e : events()) {
        if (e.event != event)
            continue;
        QString sound;
        {
            QMutexLocker l(&settingsLock);
            sound = chosen.value(e.id, e.standard);
        }
        // A file may have been deleted since it was chosen.
        if (!problem(sound).isEmpty())
            sound = e.standard;
        if (sound == "none")
            return;  // and don't silence others
        if (const quint64 id = claim(e.priority))
            QTimer::singleShot(kGatherMs, qApp, [id, sound] {
                if (holds(id))
                    start(id, sound, -1);
            });
    }
}

} // namespace Sound
