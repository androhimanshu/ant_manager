#include "Variables.h"

#include <QRegularExpression>
#include <QUrl>

#include <cmath>
#include <functional>

namespace {

constexpr int kMaxValue = 4000;

const QRegularExpression &pattern()
{
    static const QRegularExpression rx("\\{\\{([A-Za-z][A-Za-z0-9_]*)\\}\\}|\\{([A-Za-z][A-Za-z0-9_]*)\\}");
    return rx;
}

QString replace(const QString &text, const std::function<QString(const QString &name, qsizetype at)> &value)
{
    QString out;
    qsizetype last = 0;
    for (auto it = pattern().globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        out += text.mid(last, m.capturedStart() - last);
        out += m.captured(1).isEmpty() ? value(m.captured(2).toLower(), m.capturedStart()) : '{' + m.captured(1) + '}';
        last = m.capturedEnd();
    }
    return out + text.mid(last);
}

} // namespace

namespace Variables {

const QStringList &builtIn()
{
    static const QStringList list = {"round", "loop", "phone", "serial", "serial_no", "url", "title", "date", "time", "random_site"};
    return list;
}

QString nameProblem(const QString &name)
{
    static const QRegularExpression rx("^[A-Za-z][A-Za-z0-9_]{0,29}$");
    if (name.isEmpty())
        return "the variable needs a name";
    if (!rx.match(name).hasMatch() || name.endsWith('\n'))
        return "the name of a variable can only have letters, digits and _, starting with a letter";
    if (builtIn().contains(name.toLower()))
        return "\"" + name + "\" is set by the app, so choose another name";
    return {};
}

QStringList used(const QString &text)
{
    QStringList names;
    replace(text, [&](const QString &name, qsizetype) {
        if (!names.contains(name))
            names << name;
        return QString();
    });
    return names;
}

QString expand(const QString &text, const Map &values)
{
    return replace(text, [&](const QString &name, qsizetype) { return values.value(name); });
}

QString expandUrl(const QString &text, const Map &values)
{
    return replace(text, [&](const QString &name, qsizetype at) {
        const QString v = values.value(name);
        return at == 0 ? v : QString::fromLatin1(QUrl::toPercentEncoding(v, "/:"));
    });
}

QString clean(const QString &value)
{
    QString v = value.trimmed().left(kMaxValue);
    for (QChar &c : v)
        if (c.category() == QChar::Other_Control)
            c = ' ';
    return v;
}

const QStringList &comparisons()
{
    static const QStringList list = {"is", "not", "less", "more", "most", "least", "has", "not_has"};
    return list;
}

bool compare(const QString &a, const QString &how, const QString &b)
{
    if (how == "has" || how == "not_has")
        return a.contains(b, Qt::CaseInsensitive) == (how == "has");
    double x = 0, y = 0;
    const bool numbers = toNumber(a, &x) && toNumber(b, &y);
    if (how == "is" || how == "not") {
        const bool same = numbers ? x == y : a.trimmed().compare(b.trimmed(), Qt::CaseInsensitive) == 0;
        return same == (how == "is");
    }
    return numbers && (how == "less" ? x < y : how == "more" ? x > y : how == "most" ? x <= y : x >= y);
}

bool toNumber(const QString &text, double *number)
{
    static const QRegularExpression rx("^[+-]?(\\d+\\.?\\d*|\\.\\d+)$");
    const QString t = text.trimmed();
    if (t.size() > 30 || !rx.match(t).hasMatch())
        return false;
    *number = t.toDouble();
    return true;
}

QString fromNumber(double number)
{
    // Rounded, so that adding 0.1 ten times is 1.
    QString s = QString::number(std::round(number * 1e6) / 1e6, 'f', 6);
    while (s.endsWith('0'))
        s.chop(1);
    if (s.endsWith('.'))
        s.chop(1);
    return s == "-0" ? "0" : s;
}

} // namespace Variables
