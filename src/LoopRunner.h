#pragma once

#include "Loop.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QMap>
#include <QMutex>
#include <QObject>
#include <QThreadPool>

#include <atomic>
#include <memory>

class DeviceManager;

// Runs loops: one at a time on each phone, each on its own thread. A loop can run
// others as a step, on the same phone and thread. The public
// methods don't block.
class LoopRunner : public QObject
{
    Q_OBJECT
public:
    explicit LoopRunner(DeviceManager *manager, QObject *parent = nullptr);
    ~LoopRunner() override;

    // variables: values that the loop starts with.
    bool start(const QString &serial, const Loop &loop, QString *error, const Variables::Map &variables = {});
    // Returns false if nothing is running. The current step is finished first.
    bool stop(const QString &serial);
    bool isRunning(const QString &serial) const;
    // How the loop on this phone is doing, or how the last one went.
    QJsonObject status(const QString &serial) const;
    // What the last command of the loop on this phone wrote. Not part of status(),
    // which is sent to other programs.
    QString output(const QString &serial) const;
    // The variables of the loop on this phone, without the built-in ones. Not part of status() either.
    Variables::Map variables(const QString &serial) const;
    // The steps that status() is about.
    QList<LoopStep> steps(const QString &serial) const;

signals:
    void changed(const QString &serial, const QJsonObject &status);
    void finished(const QString &serial, bool ok);

private:
    struct Run;
    enum class Result { Ok, Failed, PhoneGone };

    void execute(const std::shared_ptr<Run> &run);
    // How a loop went that has ended, or was stopped.
    struct Progress {
        QString error;
        int round = 0, reruns = 0;
        QStringList results;  // of its steps, in the last round
    };
    // inner: another loop runs it, whose progress status() shows.
    Progress runRounds(Run &run, const Loop &loop, bool inner);
    Result runLoop(Run &run, const LoopStep &step, QString *error);
    Result runStep(Run &run, const LoopStep &step, QString *error);
    Result switchTab(Run &run, const LoopStep &step, QString *error);
    Result storeIp(Run &run, QString *error);
    Result set(Run &run, const LoopStep &step, QString *error);
    Variables::Map values(const Run &run) const;  // all, with the built-in ones
    Result touch(Run &run, const QString &command, const QHash<QString, QString> &params, QString *error);
    // Waits until the condition is true: see LoopStep::check.
    Result waitFor(Run &run, const QString &check, const QString &text, double seconds, QString *error);
    // Answers an if: Ok = yes, Failed = no.
    Result condition(Run &run, const LoopStep &step, QString *error);
    Result command(Run &run, const LoopStep &step, QString *error, QString *output = nullptr);
    Result sound(Run &run, const LoopStep &step, QString *error);
    Result open(Run &run, const LoopStep &step, QString *error);
    bool sleep(const Run &run, qint64 ms) const;  // false if stopped
    // ended: the loop no longer counts as running, from the same moment on.
    void update(const Run &run, const QJsonObject &changes, bool ended = false);

    DeviceManager *m_manager;
    mutable QMutex m_lock;
    QMap<QString, std::shared_ptr<Run>> m_runs;  // running
    QMap<QString, QJsonObject> m_status;
    QMap<QString, QList<LoopStep>> m_steps;
    QMap<QString, QString> m_output;
    QMap<QString, Variables::Map> m_variables;
    QThreadPool m_pool;
};
