#include "Theme.h"

#include <QFontDatabase>

namespace Theme {

void loadFonts()
{
    for (const char *f : {":/fonts/B612-Regular.ttf", ":/fonts/B612-Bold.ttf", ":/fonts/B612Mono-Regular.ttf"})
        QFontDatabase::addApplicationFont(f);
}

QFont legendFont(int px, bool bold, qreal spacing)
{
    QFont f(Sans);
    f.setPixelSize(px);
    f.setBold(bold);
    f.setLetterSpacing(QFont::AbsoluteSpacing, spacing);
    return f;
}

QFont monoFont(int px)
{
    QFont f(Mono);
    f.setPixelSize(px);
    return f;
}

QString styleSheet()
{
    QString s = R"(
QMainWindow, #root { background: @cabin; }
QWidget { font-family: '@sans'; color: @legend; }
QLabel { background: transparent; }
QScrollArea, #rack, #qt_scrollarea_viewport { background: transparent; border: none; }
QScrollBar:vertical { background: transparent; width: 8px; }
QScrollBar::handle:vertical { background: @panelLo; border-radius: 3px; min-height: 30px; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }

QPushButton {
    background: @face; color: @legend; border: 1px solid @bezel; border-radius: 3px;
    padding: 7px 12px; font-weight: bold; font-size: 11px; }
QPushButton:hover { border-color: @legendDim; }
QPushButton:pressed { background: #12171A; padding-top: 8px; padding-bottom: 6px; }
QPushButton:focus { border: 2px solid @cyan; }
QPushButton:disabled { color: @unlit; background: #262D33; border-color: #1A1F23; }
QPushButton#small { padding: 5px 2px; font-size: 10px; }
QPushButton#quiet { background: transparent; border: 1px solid @panelLo; color: @legendDim; }
QPushButton#quiet:hover { color: @legend; border-color: @legendDim; }
QPushButton#quiet:focus { border: 2px solid @cyan; }

QLineEdit, QSpinBox, QDoubleSpinBox {
    background: @face; border: 1px solid @bezel; border-radius: 3px; padding: 6px 8px;
    selection-background-color: @cyan; selection-color: #000; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus { border: 2px solid @cyan; }
QComboBox { background: @face; border: 1px solid @bezel; border-radius: 3px; padding: 6px 8px; }
QComboBox:focus { border: 2px solid @cyan; }
QComboBox QAbstractItemView, QMenu { background: @face; color: @legend; border: 1px solid @panelLo;
    selection-background-color: @cyan; selection-color: #000; }
QMenu::item { padding: 6px 18px; }
QMenu::item:selected { background: @cyan; color: #000; }
QCheckBox { spacing: 8px; color: @legendDim; }
QCheckBox::indicator { width: 14px; height: 14px; border: 1px solid @legendDim;
    border-radius: 2px; background: @face; }
QCheckBox::indicator:checked { background: @green; border-color: @green; }
QCheckBox:focus { color: @cyan; }

QTextBrowser#display { background: @display; border: 6px solid @bezel; border-radius: 4px;
    padding: 8px; font-size: 12px; }
QTreeWidget#elements, QListWidget#elements { background: @display; border: 6px solid @bezel; border-radius: 4px; }
QTreeWidget#elements::item, QListWidget#elements::item { padding: 4px; }
QTreeWidget#elements::item:selected, QListWidget#elements::item:selected { background: @cyan; color: #000; }
QHeaderView::section { background: @face; color: @legendDim; border: none; padding: 5px; font-size: 11px; }
QSplitter::handle { background: transparent; }
QDialog, QMessageBox { background: @panel; }
QToolTip { background: @face; color: @legend; border: 1px solid @panelLo; }
)";
    const std::pair<const char *, QString> vars[] = {
        {"@cabin", Cabin},   {"@panelLo", PanelLo}, {"@panel", Panel},     {"@legendDim", LegendDim},
        {"@legend", Legend}, {"@face", Face},       {"@bezel", Bezel},     {"@unlit", Unlit},
        {"@cyan", Cyan},     {"@green", Green},     {"@display", Display}, {"@sans", Sans},
    };
    for (const auto &[k, v] : vars)
        s.replace(k, v);
    return s;
}

} // namespace Theme
