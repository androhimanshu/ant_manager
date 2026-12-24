"""PySide6 dashboard, styled as an aircraft overhead panel.

Dark-cockpit rule: a lamp is lit only when something is not normal.
Amber ON  = that phone is in airplane mode.
Amber FAULT = the phone can't be controlled (or the last action failed).
Cyan WAIT = a command is running.
"""
from __future__ import annotations

import html
import os
import threading
import time

from PySide6.QtCore import (QEasingCurve, QObject, QPoint, QRect, QRectF, QSize, Qt, QTimer,
                            QVariantAnimation, Signal)
from PySide6.QtGui import (QColor, QFont, QFontDatabase, QGuiApplication, QIcon, QPainter, QPen,
                           QPixmap)
from PySide6.QtWidgets import (
    QAbstractButton, QApplication, QCheckBox, QDialog, QDialogButtonBox, QDoubleSpinBox,
    QFormLayout, QFrame, QHBoxLayout, QLabel, QLayout, QLineEdit, QMainWindow, QMessageBox,
    QPushButton, QScrollArea, QSpinBox, QSplitter, QTextBrowser, QVBoxLayout, QWidget,
)

from . import __version__, adb, sound
from .config import Config
from .manager import Device, DeviceManager
from .server import ApiServer, lan_ip

# ------------------------------------------------------------------ tokens
CABIN = "#22292F"       # window background
PANEL = "#56636E"       # overhead panel module
PANEL_HI = "#6E7B86"    # top bevel
PANEL_LO = "#3C464F"    # bottom bevel / seams
LEGEND = "#F1F3EE"      # printed panel legend
LEGEND_DIM = "#C5CDD2"  # secondary text on panel
FACE = "#1B2126"        # push-button face
UNLIT = "#434C55"       # legend of an unlit lamp
AMBER = "#FFA31A"
GREEN = "#52E08C"
CYAN = "#48D2F2"
DISPLAY = "#000000"

SANS, MONO = "B612", "B612 Mono"
FONT_DIR = os.path.join(os.path.dirname(__file__), "fonts")

QSS = f"""
QMainWindow, #root {{ background: {CABIN}; }}
QWidget {{ font-family: '{SANS}'; color: {LEGEND}; }}
QLabel {{ background: transparent; }}
QScrollArea, #rack, #rackwrap, #qt_scrollarea_viewport {{ background: transparent; border: none; }}
QScrollBar:vertical {{ background: transparent; width: 8px; }}
QScrollBar::handle:vertical {{ background: {PANEL_LO}; border-radius: 3px; min-height: 30px; }}
QScrollBar::add-line, QScrollBar::sub-line {{ height: 0; }}

/* Panel push buttons: dark face, printed legend */
QPushButton {{
    background: {FACE}; color: {LEGEND}; border: 1px solid #0E1215; border-radius: 3px;
    padding: 7px 12px; font-weight: bold; font-size: 11px; letter-spacing: 1px; }}
QPushButton:hover {{ border-color: {LEGEND_DIM}; }}
QPushButton:pressed {{ background: #12171A; padding-top: 8px; padding-bottom: 6px; }}
QPushButton:focus {{ border: 2px solid {CYAN}; }}
QPushButton:disabled {{ color: {UNLIT}; background: #262D33; border-color: #1A1F23; }}
QPushButton#quiet {{ background: transparent; border: 1px solid {PANEL_LO}; color: {LEGEND_DIM}; }}
QPushButton#quiet:hover {{ color: {LEGEND}; border-color: {LEGEND_DIM}; }}
QPushButton#quiet:focus {{ border: 2px solid {CYAN}; }}

QLineEdit, QSpinBox, QDoubleSpinBox {{
    background: {FACE}; border: 1px solid #0E1215; border-radius: 3px; padding: 6px 8px;
    selection-background-color: {CYAN}; selection-color: #000; }}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus {{ border: 2px solid {CYAN}; }}
QCheckBox {{ spacing: 8px; color: {LEGEND_DIM}; }}
QCheckBox::indicator {{ width: 14px; height: 14px; border: 1px solid {LEGEND_DIM};
    border-radius: 2px; background: {FACE}; }}
QCheckBox::indicator:checked {{ background: {GREEN}; border-color: {GREEN}; }}
QCheckBox:focus {{ color: {CYAN}; }}

QTextBrowser#display {{ background: {DISPLAY}; border: 6px solid #0E1215; border-radius: 4px;
    padding: 8px; font-size: 12px; }}
QSplitter::handle {{ background: transparent; }}
QDialog, QMessageBox {{ background: {PANEL}; }}
QToolTip {{ background: {FACE}; color: {LEGEND}; border: 1px solid {PANEL_LO}; }}
"""


def load_fonts():
    for f in ("B612-Regular.ttf", "B612-Bold.ttf", "B612Mono-Regular.ttf"):
        QFontDatabase.addApplicationFont(os.path.join(FONT_DIR, f))


def legend_font(px: int, bold: bool = True, spacing: float = 1.2) -> QFont:
    f = QFont(SANS)
    f.setPixelSize(px)
    f.setBold(bold)
    f.setLetterSpacing(QFont.AbsoluteSpacing, spacing)
    return f


def legend(text: str, px: int = 11, color: str = LEGEND) -> QLabel:
    """A printed panel legend (uppercase, as engraved on real panels)."""
    lab = QLabel(text.upper())
    lab.setFont(legend_font(px))
    lab.setStyleSheet(f"color: {color};")
    return lab


def mix(a: str, b: str, t: float) -> QColor:
    ca, cb = QColor(a), QColor(b)
    return QColor(int(ca.red() + (cb.red() - ca.red()) * t),
                  int(ca.green() + (cb.green() - ca.green()) * t),
                  int(ca.blue() + (cb.blue() - ca.blue()) * t))


def app_icon() -> QIcon:
    pm = QPixmap(128, 128)
    pm.fill(Qt.transparent)
    p = QPainter(pm)
    p.setRenderHint(QPainter.Antialiasing)
    p.setPen(Qt.NoPen)
    p.setBrush(QColor("#0E1215"))
    p.drawRoundedRect(4, 4, 120, 120, 14, 14)
    p.setBrush(QColor(FACE))
    p.drawRoundedRect(14, 14, 100, 100, 8, 8)
    p.setPen(QColor(AMBER))
    p.setFont(legend_font(40, spacing=2))
    p.drawText(QRect(14, 40, 100, 60), Qt.AlignCenter, "ON")
    p.end()
    return QIcon(pm)


# ------------------------------------------------------------- flow layout
class FlowLayout(QLayout):
    def __init__(self, parent=None, spacing=4):
        super().__init__(parent)
        self._items, self._spacing = [], spacing

    def addItem(self, item):
        self._items.append(item)

    def count(self):
        return len(self._items)

    def itemAt(self, i):
        return self._items[i] if 0 <= i < len(self._items) else None

    def takeAt(self, i):
        return self._items.pop(i) if 0 <= i < len(self._items) else None

    def expandingDirections(self):
        return Qt.Orientation(0)

    def hasHeightForWidth(self):
        return True

    def heightForWidth(self, w):
        return self._layout(QRect(0, 0, w, 0), True)

    def setGeometry(self, rect):
        super().setGeometry(rect)
        self._layout(rect, False)

    def sizeHint(self):
        return self.minimumSize()

    def minimumSize(self):
        s = QSize()
        for it in self._items:
            s = s.expandedTo(it.minimumSize())
        return s

    def _layout(self, rect, test):
        x, y, line_h = rect.x(), rect.y(), 0
        for it in self._items:
            w = it.sizeHint().width()
            if x + w > rect.right() + 1 and line_h > 0:
                x, y, line_h = rect.x(), y + line_h + self._spacing, 0
            if not test:
                it.setGeometry(QRect(QPoint(x, y), it.sizeHint()))
            x += w + self._spacing
            line_h = max(line_h, it.sizeHint().height())
        return y + line_h - rect.y()


# -------------------------------------------------------------- annunciator
class Annunciator(QAbstractButton):
    """Square illuminated push-button with a two-part legend (Airbus style)."""

    def __init__(self, upper="FAULT", lower="ON", size=96, parent=None):
        super().__init__(parent)
        self.upper, self.lower = upper, lower
        self.setFixedSize(size, size)
        self.setCursor(Qt.PointingHandCursor)
        self.setFocusPolicy(Qt.StrongFocus)
        self._lit = {"upper": None, "lower": None}   # colour or None
        self._lamp = {"upper": 0.0, "lower": 0.0}    # 0..1 warm-up
        self._anims = {}

    def set_lamps(self, upper: str | None, lower: str | None, lower_text: str = "ON"):
        self.lower = lower_text
        for part, col in (("upper", upper), ("lower", lower)):
            if self._lit[part] == col:
                continue
            was_lit = self._lit[part] is not None
            self._lit[part] = col
            if col is not None and not was_lit:
                self._warm(part)       # lamp warms up, the one motion in the UI
            else:
                self._lamp[part] = 1.0 if col else 0.0
        self.update()

    def _warm(self, part):
        a = QVariantAnimation(self, startValue=0.0, endValue=1.0, duration=160,
                              easingCurve=QEasingCurve.OutCubic)
        a.valueChanged.connect(lambda v, p=part: (self._lamp.__setitem__(p, v), self.update()))
        self._anims[part] = a
        a.start()

    def paintEvent(self, _):
        p = QPainter(self)
        p.setRenderHint(QPainter.Antialiasing)
        r = QRectF(self.rect()).adjusted(1, 1, -1, -1)
        p.setPen(Qt.NoPen)
        p.setBrush(QColor("#0E1215"))                       # bezel
        p.drawRoundedRect(r, 5, 5)
        face = r.adjusted(5, 5, -5, -5)
        if self.isDown():
            face.translate(0, 1)
        p.setBrush(QColor("#262D33" if not self.isEnabled() else
                          "#14191D" if self.isDown() else FACE))
        p.drawRoundedRect(face, 3, 3)

        lit_any = [c for c in self._lit.values() if c]
        if lit_any:                                         # faint glow on the face
            g = QColor(lit_any[-1])
            g.setAlpha(int(28 * max(self._lamp.values())))
            p.setBrush(g)
            p.drawRoundedRect(face, 3, 3)

        h = face.height() / 2
        for part, text, rect in (("upper", self.upper, QRectF(face.x(), face.y() + 4, face.width(), h)),
                                 ("lower", self.lower, QRectF(face.x(), face.y() + h - 4, face.width(), h))):
            col = self._lit[part]
            t = self._lamp[part] if col else 0.0
            c = mix(UNLIT, col, t) if col else QColor(UNLIT if self.isEnabled() else "#353C43")
            p.setFont(legend_font(max(11, int(self.height() * (0.15 if part == "lower" else 0.12))),
                                  spacing=1.5))
            if col and t > 0.5:                              # halo
                halo = QColor(col)
                halo.setAlpha(int(70 * t))
                p.setPen(halo)
                for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                    p.drawText(rect.translated(dx, dy), Qt.AlignCenter, text)
            p.setPen(c)
            p.drawText(rect, Qt.AlignCenter, text)

        if self.hasFocus():
            p.setPen(QPen(QColor(CYAN), 2))
            p.setBrush(Qt.NoBrush)
            p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 5, 5)
        p.end()


class PanelModule(QFrame):
    """Flat panel module with a subtle top/bottom bevel."""

    def paintEvent(self, e):
        p = QPainter(self)
        r = self.rect()
        p.fillRect(r, QColor(PANEL))
        p.setPen(QColor(PANEL_HI))
        p.drawLine(r.topLeft(), r.topRight())
        p.setPen(QColor(PANEL_LO))
        p.drawLine(r.bottomLeft(), r.bottomRight())
        p.end()
        super().paintEvent(e)


# ------------------------------------------------------------ phone module
class PhoneModule(PanelModule):
    action = Signal(str, str)  # serial, action

    def __init__(self, serial: str):
        super().__init__()
        self.serial = serial
        self.setFixedSize(212, 330)
        lay = QVBoxLayout(self)
        lay.setContentsMargins(16, 16, 16, 14)
        lay.setSpacing(0)

        self.name = QLabel()
        self.name.setFont(legend_font(14, spacing=1.0))
        lay.addWidget(self.name)
        lay.addSpacing(3)
        self.meta = QLabel()
        self.meta.setStyleSheet(f"color: {LEGEND_DIM}; font-size: 11px;")
        self.meta.setTextInteractionFlags(Qt.TextSelectableByMouse)
        lay.addWidget(self.meta)
        lay.addStretch(1)

        lay.addWidget(legend("Airplane mode", 10), 0, Qt.AlignHCenter)
        lay.addSpacing(6)
        self.button = Annunciator(size=100)
        self.button.setToolTip("Press to toggle airplane mode")
        self.button.clicked.connect(lambda: self.action.emit(self.serial, "toggle"))
        lay.addWidget(self.button, 0, Qt.AlignHCenter)
        lay.addSpacing(10)
        self.cycle = QPushButton("CYCLE")
        self.cycle.setToolTip("Turn airplane mode on, wait, then turn it off (gets a new mobile IP)")
        self.cycle.setFixedWidth(100)
        self.cycle.setCursor(Qt.PointingHandCursor)
        self.cycle.clicked.connect(lambda: self.action.emit(self.serial, "cycle"))
        lay.addWidget(self.cycle, 0, Qt.AlignHCenter)
        lay.addStretch(1)

        self.battery = QLabel()
        self.battery.setStyleSheet(f"color: {LEGEND_DIM}; font-size: 11px;")
        lay.addWidget(self.battery)
        lay.addSpacing(4)
        self.note = QLabel()
        self.note.setWordWrap(True)
        self.note.setFixedHeight(30)
        self.note.setAlignment(Qt.AlignLeft | Qt.AlignTop)
        lay.addWidget(self.note)

    def update_from(self, d: Device):
        fm = self.name.fontMetrics()
        self.name.setText(fm.elidedText(d.title.upper(), Qt.ElideRight, 180))
        self.name.setToolTip(d.title)
        link = "Wi-Fi" if d.transport == "wifi" else "USB"
        self.meta.setText(f"{d.serial}\n{link}" + (f", Android {d.android}" if d.android else ""))

        fault, note, note_col = False, "", LEGEND_DIM
        if not d.online:
            fault = True
            note = {"unauthorized": "Allow USB debugging on the phone.",
                    "offline": "Phone is offline. Reconnect it.",
                    "no permissions": "Fix adb permissions (udev rules)."}.get(
                        d.state, f"Phone is {d.state}.")
            note_col = AMBER
        elif d.last_time and d.last_ok is False:
            fault, note_col = True, AMBER
            note = f"{d.last_action.capitalize()} failed. Details are in the log." 
        elif d.last_time:
            note = f"{d.last_action.capitalize()} done at {time.strftime('%H:%M', time.localtime(d.last_time))}."

        if d.busy:
            self.button.set_lamps(None, CYAN, "WAIT")
            note, note_col = d.busy_text, CYAN
        else:
            self.button.set_lamps(AMBER if fault else None, AMBER if d.airplane else None, "ON")

        self.note.setText(note)
        self.note.setToolTip(d.last_message if d.last_ok is False else "")
        self.note.setStyleSheet(f"color: {note_col}; font-size: 11px;")
        if d.battery is not None:
            self.battery.setText(f"Battery {d.battery}%" + (", charging" if d.charging else ""))
        else:
            self.battery.setText("Battery unknown")
        ready = d.online and not d.busy
        self.button.setEnabled(ready)
        self.cycle.setEnabled(ready)


# ---------------------------------------------------------------- dialogs
class SettingsDialog(QDialog):
    def __init__(self, cfg: Config, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Settings")
        self.setMinimumWidth(420)
        f = QFormLayout(self)
        f.setSpacing(12)
        f.setContentsMargins(20, 20, 20, 20)
        self.host = QLineEdit(cfg.host)
        self.port = QSpinBox(); self.port.setRange(1, 65535); self.port.setValue(cfg.port)
        self.key = QLineEdit(cfg.api_key)
        self.key.setPlaceholderText("Leave empty to allow any caller")
        self.delay = QDoubleSpinBox(); self.delay.setRange(0, 120); self.delay.setSuffix(" s")
        self.delay.setValue(cfg.cycle_delay)
        self.poll = QSpinBox(); self.poll.setRange(1, 120); self.poll.setSuffix(" s")
        self.poll.setValue(cfg.poll_interval)
        self.sound = QCheckBox("Beep when an action finishes"); self.sound.setChecked(cfg.sound)
        self.auto = QCheckBox("Start the API server on launch"); self.auto.setChecked(cfg.autostart_server)
        f.addRow("Listen on address", self.host)
        f.addRow("Port", self.port)
        f.addRow("API key", self.key)
        f.addRow("Cycle wait", self.delay)
        f.addRow("Check phones every", self.poll)
        f.addRow("", self.sound)
        f.addRow("", self.auto)
        bb = QDialogButtonBox(QDialogButtonBox.Save | QDialogButtonBox.Cancel)
        bb.accepted.connect(self.accept)
        bb.rejected.connect(self.reject)
        f.addRow(bb)

    def apply(self, cfg: Config):
        cfg.host = self.host.text().strip() or "0.0.0.0"
        cfg.port = self.port.value()
        cfg.api_key = self.key.text().strip()
        cfg.cycle_delay = self.delay.value()
        cfg.poll_interval = self.poll.value()
        cfg.sound = self.sound.isChecked()
        cfg.autostart_server = self.auto.isChecked()


class Bridge(QObject):
    """Carries events from worker / server threads to the GUI thread."""
    event = Signal(str, object)


# -------------------------------------------------------------- main window
class MainWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self.cfg = Config.load()
        self.bridge = Bridge()
        self.bridge.event.connect(self._on_event)
        self.manager = DeviceManager(self.bridge.event.emit, self.cfg.cycle_delay)
        self.server: ApiServer | None = None
        self.modules: dict[str, PhoneModule] = {}
        self.requests = 0

        self.setWindowTitle("Ant Manager")
        self.setWindowIcon(app_icon())
        self.resize(1280, 800)
        self.setStyleSheet(QSS)
        self._build()

        self.timer = QTimer(self, timeout=self.refresh)
        self.timer.start(self.cfg.poll_interval * 1000)
        self.refresh()
        if self.cfg.autostart_server:
            self.start_server()
        self.log("info", f"Ant Manager {__version__} started.")

    # ............................................................ layout
    def _build(self):
        root = QWidget(objectName="root")
        self.setCentralWidget(root)
        outer = QVBoxLayout(root)
        outer.setContentsMargins(24, 20, 24, 20)
        outer.setSpacing(16)

        # header: name + plain-language summary | server
        hdr = QHBoxLayout()
        hdr.setSpacing(10)
        names = QVBoxLayout()
        names.setSpacing(2)
        title = QLabel("Ant Manager")
        title.setFont(legend_font(22, spacing=0.5))
        self.summary = QLabel()
        self.summary.setStyleSheet(f"color: {LEGEND_DIM};")
        names.addWidget(title)
        names.addWidget(self.summary)
        hdr.addLayout(names)
        hdr.addStretch()
        srv = QVBoxLayout()
        srv.setSpacing(2)
        self.server_line = QLabel()
        self.server_line.setTextInteractionFlags(Qt.TextSelectableByMouse)
        self.server_line.setAlignment(Qt.AlignRight)
        self.request_line = QLabel()
        self.request_line.setStyleSheet(f"color: {LEGEND_DIM}; font-size: 11px;")
        self.request_line.setAlignment(Qt.AlignRight)
        srv.addWidget(self.server_line)
        srv.addWidget(self.request_line)
        hdr.addLayout(srv)
        self.b_copy = QPushButton("COPY URL")
        self.b_copy.setObjectName("quiet")
        self.b_copy.clicked.connect(self.copy_url)
        self.b_server = QPushButton()
        self.b_server.setObjectName("quiet")
        self.b_server.clicked.connect(self.toggle_server)
        b_api = QPushButton("API HELP")
        b_api.setObjectName("quiet")
        b_api.clicked.connect(self.show_api)
        b_set = QPushButton("SETTINGS")
        b_set.setObjectName("quiet")
        b_set.clicked.connect(self.open_settings)
        for b in (self.b_copy, self.b_server, b_api, b_set):
            b.setCursor(Qt.PointingHandCursor)
            hdr.addWidget(b)
        outer.addLayout(hdr)

        # master strip: actions for every phone + adding Wi-Fi phones
        master = PanelModule()
        ml = QHBoxLayout(master)
        ml.setContentsMargins(16, 12, 16, 12)
        ml.setSpacing(8)
        ml.addWidget(legend("All phones", 11))
        ml.addSpacing(10)
        for text, act, tip in (("ON", "enable", "Turn airplane mode on for every online phone"),
                               ("OFF", "disable", "Turn airplane mode off for every online phone"),
                               ("TOGGLE", "toggle", "Flip airplane mode on every online phone"),
                               ("CYCLE", "cycle", "On, wait, off for every online phone")):
            b = QPushButton(text)
            b.setToolTip(tip)
            b.setMinimumWidth(78)
            b.setCursor(Qt.PointingHandCursor)
            b.clicked.connect(lambda _=False, a=act: self.run_all(a))
            ml.addWidget(b)
        ml.addStretch()
        self.addr = QLineEdit()
        self.addr.setPlaceholderText("Wi-Fi phone, e.g. 192.168.1.50:5555")
        self.addr.setFixedWidth(250)
        self.addr.returnPressed.connect(self.connect_wifi)
        ml.addWidget(self.addr)
        b_conn = QPushButton("ADD")
        b_conn.clicked.connect(self.connect_wifi)
        ml.addWidget(b_conn)
        ml.addSpacing(8)
        b_ref = QPushButton("RESCAN")
        b_ref.setToolTip("Look for phones again now")
        b_ref.clicked.connect(self.refresh)
        ml.addWidget(b_ref)
        self.sound_cb = QCheckBox("Beep")
        self.sound_cb.setChecked(self.cfg.sound)
        self.sound_cb.toggled.connect(self._sound_changed)
        ml.addSpacing(8)
        ml.addWidget(self.sound_cb)
        outer.addWidget(master)

        # rack of phone modules | log display
        split = QSplitter(Qt.Horizontal)
        split.setHandleWidth(16)
        self.rack = QWidget(objectName="rack")
        self.flow = FlowLayout(self.rack, spacing=4)
        self.empty = QLabel(
            "No phones found.\n\nPlug a phone in over USB with USB debugging turned on,\n"
            "or add a Wi-Fi phone by its IP address above.")
        self.empty.setAlignment(Qt.AlignCenter)
        self.empty.setStyleSheet(f"color: {LEGEND_DIM}; border: 1px dashed {PANEL};"
                                 f"border-radius: 4px; padding: 40px;")
        wrap = QWidget(objectName="rackwrap")
        wl = QVBoxLayout(wrap)
        wl.setContentsMargins(0, 0, 0, 0)
        wl.addWidget(self.empty)
        wl.addWidget(self.rack)
        wl.addStretch()
        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setWidget(wrap)
        scroll.viewport().setAutoFillBackground(False)
        split.addWidget(scroll)

        logw = QWidget()
        ll = QVBoxLayout(logw)
        ll.setContentsMargins(0, 0, 0, 0)
        ll.setSpacing(6)
        lh = QHBoxLayout()
        lh.addWidget(legend("Log", 10, LEGEND_DIM))
        lh.addStretch()
        clr = QPushButton("CLEAR")
        clr.setObjectName("quiet")
        lh.addWidget(clr)
        ll.addLayout(lh)
        self.display = QTextBrowser(objectName="display")
        clr.clicked.connect(self.display.clear)
        ll.addWidget(self.display)
        split.addWidget(logw)
        split.setSizes([880, 380])
        split.setStretchFactor(0, 1)
        outer.addWidget(split, 1)
        self._update_server_ui()
        self._render([])
        root.setFocusPolicy(Qt.ClickFocus)   # no focus ring until the user tabs
        QTimer.singleShot(0, root.setFocus)

    # ............................................................ events
    def _on_event(self, kind: str, payload):
        if kind == "devices":
            self._render(payload)
        elif kind == "log":
            level, msg = payload
            self.log({"warn": "fault"}.get(level, level), msg)
        elif kind == "request":
            client, method, path, code = payload
            self.requests += 1
            self.request_line.setText(f"{self.requests} request{'s' if self.requests != 1 else ''} "
                                      f"since launch")
            self.log("api", f"{client} {method} {path} {code}")
        elif kind == "action":
            name = payload.get("device", payload["serial"])
            if payload["ok"]:
                state = "on" if payload["airplane"] else "off"
                verb = {"cycle": "cycled, airplane mode now"}.get(payload["action"],
                                                                  "airplane mode")
                self.log("ok", f"{name}: {verb} {state} ({payload['duration_ms']} ms)")
            else:
                self.log("fault", f"{name}: {payload['action']} failed. {payload['error']}")
            if payload.get("beep"):
                self._beep(payload["ok"])
        elif kind == "batch":
            if payload.get("total"):
                self.log("ok" if payload["ok"] else "fault",
                         f"All phones, {payload['action']}: {payload['succeeded']} of "
                         f"{payload['total']} succeeded")
            else:
                self.log("fault", f"All phones, {payload['action']}: no phones are online")
            self._beep(payload["ok"])

    def _beep(self, ok: bool):
        if self.cfg.sound:
            sound.success() if ok else sound.failure()

    def _render(self, devices: list[Device]):
        serials = {d.serial for d in devices}
        for s in [s for s in self.modules if s not in serials]:
            m = self.modules.pop(s)
            self.flow.removeWidget(m)
            m.deleteLater()
        for d in devices:
            m = self.modules.get(d.serial)
            if m is None:
                m = self.modules[d.serial] = PhoneModule(d.serial)
                m.action.connect(self.run_one)
                self.flow.addWidget(m)
            m.update_from(d)
        self.empty.setVisible(not devices)
        self.rack.setVisible(bool(devices))
        online = sum(d.online for d in devices)
        air = sum(1 for d in devices if d.online and d.airplane)
        if not devices:
            self.summary.setText("Waiting for phones.")
        else:
            n = len(devices)
            self.summary.setText(f"{online} of {n} phone{'s' if n != 1 else ''} online, "
                                 f"{air} in airplane mode.")
        self.rack.updateGeometry()

    def log(self, level: str, msg: str):
        col = {"ok": GREEN, "fault": AMBER, "error": AMBER, "api": LEGEND,
               "info": CYAN}.get(level, LEGEND_DIM)
        t = time.strftime("%H:%M:%S")
        self.display.append(f"<span style='color:#5F6B74'>{t}</span>&nbsp;&nbsp;"
                            f"<span style='color:{col}'>{html.escape(msg)}</span>")

    # ........................................................... actions
    def refresh(self):
        threading.Thread(target=self.manager.refresh, daemon=True).start()

    def run_one(self, serial: str, action: str):
        self.manager.submit(self.manager.perform, serial, action, None, True, "gui")

    def run_all(self, action: str):
        self.manager.submit(self.manager.perform_many, None, action, None, "gui")

    def connect_wifi(self):
        addr = self.addr.text().strip()
        if not addr:
            return
        self.log("info", f"Adding {addr}")

        def work():
            ok, msg = adb.connect(addr)
            self.bridge.event.emit("log", ("ok" if ok else "warn", msg))
            self.manager.refresh()
        threading.Thread(target=work, daemon=True).start()
        self.addr.clear()

    def _sound_changed(self, on: bool):
        self.cfg.sound = on
        self.cfg.save()
        if on:
            sound.success()

    # ............................................................ server
    def start_server(self):
        self.server = ApiServer(
            self.manager, self.cfg.host, self.cfg.port, self.cfg.api_key,
            on_request=lambda *a: self.bridge.event.emit("request", a))
        try:
            self.server.start()
            self.log("ok", f"API server listening on {self.server.url}")
        except OSError as e:
            self.log("fault", f"API server could not use port {self.cfg.port}: {e.strerror}. "
                              f"Pick another port in Settings.")
            self.server = None
        self._update_server_ui()

    def stop_server(self):
        if self.server:
            self.server.stop()
            self.server = None
            self.log("fault", "API server stopped. Requests are not being accepted.")
        self._update_server_ui()

    def toggle_server(self):
        self.stop_server() if self.server else self.start_server()

    def _update_server_ui(self):
        if self.server and self.server.running:
            self.server_line.setText(f"API server on {self.server.url}")
            self.server_line.setStyleSheet(f"color: {LEGEND};")
            self.b_server.setText("STOP SERVER")
            self.b_copy.setEnabled(True)
        else:
            self.server_line.setText("API server stopped")
            self.server_line.setStyleSheet(f"color: {AMBER};")
            self.b_server.setText("START SERVER")
            self.b_copy.setEnabled(False)
        if not self.request_line.text():
            self.request_line.setText("No requests yet")

    def copy_url(self):
        if self.server:
            QGuiApplication.clipboard().setText(self.server.url)
            self.log("info", "Server URL copied.")

    def show_api(self):
        base = self.server.url if self.server else f"http://{lan_ip()}:{self.cfg.port}"
        key = f" -H 'X-API-Key: {self.cfg.api_key}'" if self.cfg.api_key else ""
        serial = next(iter(self.modules), "SERIAL")
        text = "\n".join([
            f"curl{key} {base}/api/devices",
            f"curl{key} -X POST {base}/api/devices/{serial}/toggle",
            f"curl{key} -X POST {base}/api/devices/{serial}/enable",
            f"curl{key} -X POST {base}/api/devices/{serial}/disable",
            f"curl{key} -X POST '{base}/api/devices/{serial}/cycle?delay=5'",
            f"curl{key} -X POST {base}/api/all/toggle",
            f"curl{key} -X POST '{base}/api/connect?address=192.168.1.50:5555'",
        ])
        box = QMessageBox(self)
        box.setWindowTitle("API help")
        box.setText("Send these requests from any device on your network. "
                    "GET works as well as POST, so a plain link can trigger an action.")
        box.setInformativeText(f"<pre style='font-family:\"{MONO}\"'>{html.escape(text)}</pre>")
        copy = box.addButton("Copy examples", QMessageBox.ActionRole)
        box.addButton(QMessageBox.Close)
        box.exec()
        if box.clickedButton() is copy:
            QGuiApplication.clipboard().setText(text)

    def open_settings(self):
        dlg = SettingsDialog(self.cfg, self)
        if dlg.exec() != QDialog.Accepted:
            return
        old = (self.cfg.host, self.cfg.port, self.cfg.api_key)
        dlg.apply(self.cfg)
        self.cfg.save()
        self.manager.cycle_delay = self.cfg.cycle_delay
        self.timer.setInterval(self.cfg.poll_interval * 1000)
        self.sound_cb.setChecked(self.cfg.sound)
        if self.server and old != (self.cfg.host, self.cfg.port, self.cfg.api_key):
            self.stop_server()
            self.start_server()
        self.log("info", "Settings saved.")

    def closeEvent(self, e):
        self.timer.stop()
        self.stop_server()
        self.manager.shutdown()
        super().closeEvent(e)


def run_gui():
    import sys
    app = QApplication(sys.argv)
    app.setApplicationName("Ant Manager")
    app.setDesktopFileName("ant-manager")
    load_fonts()
    f = QFont(SANS)
    f.setPixelSize(13)
    app.setFont(f)
    w = MainWindow()
    w.show()
    return app.exec()
