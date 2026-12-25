#pragma once

#include "Loop.h"
#include "LoopRunner.h"

#include <QJsonObject>
#include <QStringList>

class QProcess;
class QTemporaryDir;

// Points the app at simulated phones and at settings of its own, so that the
// tests can't reach real phones or the loops of the user.
class FakePhones
{
public:
    FakePhones();
    ~FakePhones();
    bool ready(QString *error) const;

    static QStringList calls(const QString &serial);  // what the phone was asked to do
    static QStringList sounds();
    static void clear();

private:
    QTemporaryDir *m_dir;
    QProcess *m_pages;
};

// Steps and loops, written briefly.
LoopStep step(const QString &type, const QString &text = {}, int count = 1);
LoopStep set(const QString &name, const QString &value, const QString &from = "text");
LoopStep ifVariable(const QString &name, const QString &compare, const QString &value);
Loop loopOf(const QList<LoopStep> &steps, int rounds = 1, const QString &name = "test");

struct Outcome {
    bool started = false, finished = false;
    QString error;    // why it did not start
    QString doing;    // the last line about it
    QStringList results;  // of each step
    Variables::Map variables;
};
Outcome run(LoopRunner &runner, const Loop &loop, const QString &serial = "FAKE1", int timeoutMs = 30000);
