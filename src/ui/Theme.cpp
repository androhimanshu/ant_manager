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
QScrollBar::handle:vertical:hover { background: @legendDim; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }

QPushButton {
    background: @face; color: @legend; border: 1px solid @bezel; border-radius: 3px;
    padding: 7px 12px; font-weight: bold; font-size: 11px; }
QPushButton:hover { background: #12171A; border-color: @panelHi; }
QPushButton:pressed { background: #0C1013; border-color: @cyan; padding-top: 8px; padding-bottom: 6px; }
QPushButton:focus { border: 2px solid @cyan; }
QPushButton:disabled { color: @unlit; background: #262D33; border-color: #1A1F23; }
QPushButton#start { background: @green; color: #06180E; padding: 9px 22px; }
QPushButton#start:hover { background: #7BEBA9; }
QPushButton#stop { color: @red; border-color: @red; padding: 9px 22px; }
QPushButton#stop:hover { background: #3A1C1B; }
QPushButton#start:disabled, QPushButton#stop:disabled { color: @unlit; background: #262D33; border-color: #1A1F23; }
QPushButton#add { background: @cyan; color: #06161B; }
QPushButton#add:hover { background: #7FE2F8; }
QPushButton#menu { padding-right: 26px; }
QPushButton#menu::menu-indicator { image: url(:/images/down.png); width: 10px; height: 6px;
    subcontrol-origin: padding; subcontrol-position: center right; right: 10px; }
QPushButton#small { padding: 5px 2px; font-size: 10px; }
QPushButton[glow="true"] { background: @amber; color: #1F1300; border-color: @amber; }
QPushButton[glow="true"]:hover { background: #FFBE5C; }
QPushButton#quiet { background: transparent; border: 1px solid @panelLo; color: @legendDim; }
QPushButton#quiet:hover { background: rgba(241, 243, 238, 6%); color: @legend; border-color: @panelHi; }
QPushButton#quiet:focus { border: 2px solid @cyan; }

QFrame#card { background: @cabin; border: 1px solid @bezel; border-radius: 4px; }
QFrame#card:hover { border-color: @panelHi; }
QFrame#card:focus { border: 2px solid @cyan; }

QLineEdit, QSpinBox, QDoubleSpinBox {
    background: @face; border: 1px solid @bezel; border-radius: 3px; padding: 6px 8px;
    selection-background-color: @cyan; selection-color: #000; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus { border: 2px solid @cyan; }
QComboBox { background: @face; border: 1px solid @bezel; border-radius: 3px; padding: 6px 8px; }
QComboBox { combobox-popup: 0; }  /* a list that scrolls, or long ones leave the screen */
QComboBox:focus { border: 2px solid @cyan; }
QComboBox::drop-down { border: none; width: 24px; }
QComboBox::down-arrow { image: url(:/images/down.png); width: 10px; height: 6px; }
QSpinBox, QDoubleSpinBox { padding-right: 24px; }
QSlider::groove:horizontal { height: 4px; background: @face; border-radius: 2px; }
QSlider::sub-page:horizontal { background: @cyan; border-radius: 2px; }
QSlider::handle:horizontal { width: 14px; height: 14px; margin: -5px 0; border-radius: 7px; background: @cyan; }
QAbstractSpinBox::up-button, QAbstractSpinBox::down-button { subcontrol-origin: border; width: 22px;
    background: transparent; border: none; }
QAbstractSpinBox::up-button { subcontrol-position: top right; }
QAbstractSpinBox::down-button { subcontrol-position: bottom right; }
QAbstractSpinBox::up-button:hover, QAbstractSpinBox::down-button:hover { background: @panelLo; }
QAbstractSpinBox::up-arrow { image: url(:/images/up.png); width: 10px; height: 6px; }
QAbstractSpinBox::down-arrow { image: url(:/images/down.png); width: 10px; height: 6px; }
QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled, QComboBox:disabled { color: @unlit; }
QComboBox QAbstractItemView, QMenu { background: @face; color: @legend; border: 1px solid @panelLo;
    selection-background-color: @cyan; selection-color: #000; }
QComboBox QAbstractItemView::item { min-height: 26px; padding: 0 6px; }
QComboBox QAbstractItemView::item:selected { background: @cyan; color: #000; }
QMenu::item { padding: 6px 18px; }
QMenu::item:selected { background: @cyan; color: #000; }
QMenu::item:disabled { color: @panelLo; background: transparent; }
QMenu::separator { height: 1px; background: @panelLo; margin: 4px 0; }
QListWidget#loops::indicator { width: 14px; height: 14px; border: 1px solid @legendDim; border-radius: 2px;
    background: @face; }
QListWidget#loops::indicator:checked { background: @green; border-color: @green; image: url(:/images/check.png); }
QListWidget#loops::item:disabled { color: @unlit; }
QCheckBox { spacing: 8px; color: @legendDim; }
QCheckBox::indicator { width: 14px; height: 14px; border: 1px solid @legendDim;
    border-radius: 2px; background: @face; }
QCheckBox::indicator:checked { background: @green; border-color: @green; image: url(:/images/check.png); }
QCheckBox:focus, QRadioButton:focus { color: @cyan; }
QRadioButton { spacing: 8px; color: @legendDim; }
QRadioButton::indicator { width: 12px; height: 12px; border: 1px solid @legendDim; border-radius: 7px; background: @face; }
QRadioButton::indicator:checked { background: @green; border: 3px solid @face; width: 8px; height: 8px; }
QTableWidget::indicator { width: 14px; height: 14px; border: 1px solid @legendDim; border-radius: 2px; background: @face; }
QTableWidget::indicator:checked { background: @green; border-color: @green; image: url(:/images/check.png); }

QTextBrowser#display { background: @display; border: 6px solid @bezel; border-radius: 4px;
    padding: 8px; font-size: 12px; }
QTreeWidget#elements, QListWidget#elements { background: @display; border: 6px solid @bezel; border-radius: 4px; }
QTreeWidget#elements::item, QListWidget#elements::item { padding: 4px; }
QTreeWidget#elements::item:selected, QListWidget#elements::item:selected { background: @cyan; color: #000; }
QListWidget#loops, QListWidget#steps { background: @display; border: 1px solid @bezel; border-radius: 4px;
    outline: none; }
QListWidget#loops::item { padding: 8px 6px; border-left: 3px solid transparent; }
QListWidget#loops::item:hover { background: #12181C; }
QListWidget#loops::item:selected { background: #1B2C35; color: @legend; border-left: 3px solid @cyan; }
QListWidget#steps::item { padding: 6px 4px; border-left: 3px solid transparent; }
QListWidget#steps::item:hover { background: rgba(72, 210, 242, 8%); }
QListWidget#steps::item:selected { background: #1B2C35; color: @legend; border-left: 3px solid @cyan; }

QFrame#card { background: @cabin; border: 1px solid @bezel; border-radius: 4px; }
QFrame#card:hover { border-color: @panelHi; }
QFrame#card:focus { border: 2px solid @cyan; }

QProgressBar { background: @bezel; border: none; border-radius: 3px; }
QProgressBar::chunk { background: @green; border-radius: 3px; }
QProgressBar::chunk:indeterminate { background: @cyan; }
QProgressBar[failed="true"]::chunk { background: @amber; }
QTableWidget { background: @display; alternate-background-color: @display; border: 1px solid @bezel; border-radius: 4px;
    outline: none; }
QTableWidget::item { padding: 5px; }
QTableWidget::item:selected { background: #1B2C35; color: @legend; }
QHeaderView::section { background: @face; color: @legendDim; border: none; padding: 5px; font-size: 11px; }
QSplitter::handle { background: transparent; }
QDialog, QMessageBox { background: @panel; }
QToolTip { background: @face; color: @legend; border: 1px solid @panelLo; }
)";
    const std::pair<const char *, QString> vars[] = {
        {"@cabin", Cabin},   {"@panelLo", PanelLo}, {"@panelHi", PanelHi}, {"@panel", Panel},
        {"@legendDim", LegendDim}, {"@legend", Legend}, {"@face", Face},       {"@bezel", Bezel},
        {"@unlit", Unlit},   {"@cyan", Cyan},     {"@green", Green},     {"@display", Display},
        {"@sans", Sans},     {"@red", Red},     {"@amber", Amber},
    };
    for (const auto &[k, v] : vars)
        s.replace(k, v);
    return s;
}

} // namespace Theme
