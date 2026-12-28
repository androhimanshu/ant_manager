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

    // variables: values that the loop starts with. test: it is left out of the run history.
    bool start(const QString &serial, const Loop &loop, QString *error, const Variables::Map &variables = {}, bool test = false);
    // Whether to keep a picture of the screen when a loop fails.
    void setFailurePictures(bool on) { m_failurePictures = on; }
    // Returns false if nothing is running. The current step is finished first.
    bool stop(const QString &serial);
    // A person says that they completed the CAPTCHA that the loop on this phone waits for.
    void personIsDone(const QString &serial);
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
    void historyChanged();  // a run was added to it
    void finished(const QString &serial, bool ok);
    // The same, for messages. Not for a test of one step, or a loop that was stopped.
    void runEnded(const QString &loop, const QString &phone, bool ok, const QString &summary);
    void personNeeded(const QString &serial);  // for a CAPTCHA. Again every minute until it is done

private:
    struct Run;
    enum class Result { Ok, Failed, PhoneGone };

    void execute(const std::shared_ptr<Run> &run);
    // Keeps the screen on until the run has ended. On a thread of its own, as steps can take long.
    void keepAwake(const std::shared_ptr<Run> &run);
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
    // Taps a random point in the area, or in the element that is there now.
    Result tapArea(Run &run, const LoopStep &step, QString *error);
    Result switchTab(Run &run, const LoopStep &step, QString *error);  // or closes it
    // The tabs that steps opened with an id of their own, on each phone. -1 = none. They are kept
    // after the loop, so that other loops and tests of single steps find them too.
    int tabOf(const QString &serial, const QString &id) const;
    void setTab(const QString &serial, const QString &id, int tab);
    int openTab(Run &run, QString *error);  // the one that is shown, -1 = none
    Result nameTab(Run &run, const LoopStep &step, QString *error);
    Result storeIp(Run &run, QString *error);
    // What the page shows after the text of the step, or to the right of it.
    Result readPage(Run &run, const LoopStep &step, QString *error, QString *value);
    Result waitForBattery(Run &run, const LoopStep &step, QString *error);
    // Taps the buttons of Loop::popups that are on the screen. Returns how many.
    int closePopups(Run &run);
    // Only people complete CAPTCHAs. This looks for one and, if it is there, waits until a
    // person has done so. error: why it failed, such as nobody did in time.
    Result waitForPerson(Run &run, int seconds, QString *error);
    bool needsPerson(Run &run);  // for a CAPTCHA that is on the screen now
    enum class Captcha { None, Shown, Done, Unknown };
    // anywhere: also counts one that is scrolled out of view.
    Captcha findCaptcha(Run &run, bool anywhere);
    Result set(Run &run, const LoopStep &step, QString *error);
    void setVariable(Run &run, const QString &name, const QString &value);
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

    void remember(const Run &run, const Progress &progress, const QString &result, const QString &summary);

    DeviceManager *m_manager;
    std::atomic<bool> m_failurePictures{true};
    mutable QMutex m_lock;
    QMap<QString, std::shared_ptr<Run>> m_runs;  // running
    QMap<QString, QJsonObject> m_status;
    QMap<QString, QList<LoopStep>> m_steps;
    QMap<QString, QMap<QString, int>> m_tabs;  // see tabOf()
    QMap<QString, QString> m_output;
    QMap<QString, Variables::Map> m_variables;
    QThreadPool m_pool;
};
