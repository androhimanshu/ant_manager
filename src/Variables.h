#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

// Values that the steps of a loop keep and use, as {name} in their texts.
namespace Variables {

using Map = QMap<QString, QString>;  // names are in lower case

// Set by the app: round, loop, phone, serial, url, title, date, time.
const QStringList &builtIn();
QString nameProblem(const QString &name);  // of one that a step sets
// The names used in a text, in lower case.
QStringList used(const QString &text);
// Replaces {name} by the value, or nothing if there is none, and {{name}} by {name}.
// Values are not searched for further names.
QString expand(const QString &text, const Map &values);
// For an address: also encodes what would change its structure, except at its start.
QString expandUrl(const QString &text, const Map &values);
// Without line breaks and such, and not too long.
QString clean(const QString &value);

// is, not, less, more, most, least, has, not_has
const QStringList &comparisons();
// As numbers if both are, else as text, ignoring case. Text is neither less nor more.
bool compare(const QString &a, const QString &how, const QString &b);

// A plain number such as 5, -2 or 1.5.
bool toNumber(const QString &text, double *number);
QString fromNumber(double number);

} // namespace Variables
