#pragma once

#include <QColor>
#include <QFont>
#include <QString>

// Overhead-panel design tokens. State colours: red = airplane mode on,
// green = airplane mode off, grey = unknown, amber = something needs attention.
namespace Theme {
inline const QString Cabin = "#22292F";
inline const QString Panel = "#56636E";
inline const QString PanelHi = "#6E7B86";
inline const QString PanelLo = "#3C464F";
inline const QString Legend = "#F1F3EE";
inline const QString LegendDim = "#C5CDD2";
inline const QString Face = "#1B2126";
inline const QString Bezel = "#0E1215";
inline const QString Unlit = "#434C55";
inline const QString Amber = "#FFA31A";
inline const QString Red = "#FF5A4F";
inline const QString Green = "#52E08C";
inline const QString Cyan = "#48D2F2";
inline const QString Display = "#000000";

inline const QString Sans = "B612";
inline const QString Mono = "B612 Mono";

void loadFonts();
QString styleSheet();
QFont legendFont(int px, bool bold = true, qreal spacing = 1.2);
QFont monoFont(int px);
} // namespace Theme
