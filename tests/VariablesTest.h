#pragma once

#include <QObject>

// What needs no phone: comparing values, and how steps are stored and checked.
class VariablesTest : public QObject
{
    Q_OBJECT
private slots:
    void compare_data();
    void compare();
    void lessAndMore();
    void namesInText();
    void stepsAreStored();
    void wrongStepsAreRefused();
    void importAndExport();
    void importRenames();
    void wrongFilesAreRefused();
    void anIfSpansItsSteps();
};
