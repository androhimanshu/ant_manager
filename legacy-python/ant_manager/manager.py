"""Device state + thread-safe action execution."""
from __future__ import annotations

import threading
import time
from concurrent.futures import ThreadPoolExecutor
from dataclasses import asdict, dataclass, field
from typing import Callable

from . import adb

ACTIONS = ("toggle", "enable", "disable", "cycle")


@dataclass
class Device:
    serial: str
    state: str = "unknown"
    transport: str = "usb"
    manufacturer: str = ""
    model: str = ""
    android: str = ""
    sdk: int = 0
    battery: int | None = None
    charging: bool = False
    airplane: bool | None = None
    busy: bool = False
    busy_text: str = ""
    last_action: str = ""
    last_ok: bool | None = None
    last_message: str = ""
    last_time: float = 0.0
    actions_ok: int = 0
    actions_failed: int = 0

    @property
    def online(self) -> bool:
        return self.state == "device"

    @property
    def title(self) -> str:
        name = " ".join(x for x in (self.manufacturer, self.model) if x)
        return name or self.serial

    def to_dict(self) -> dict:
        d = asdict(self)
        d["online"] = self.online
        d["title"] = self.title
        return d


EventFn = Callable[[str, object], None]


class DeviceManager:
    """Owns device state. Actions on different devices run in parallel;
    actions on the same device are serialized with a per-device lock."""

    def __init__(self, on_event: EventFn | None = None, cycle_delay: float = 3.0):
        self.on_event: EventFn = on_event or (lambda *_: None)
        self.cycle_delay = cycle_delay
        self._devices: dict[str, Device] = {}
        self._lock = threading.RLock()
        self._dev_locks: dict[str, threading.Lock] = {}
        self._refresh_lock = threading.Lock()
        self._pool = ThreadPoolExecutor(max_workers=16, thread_name_prefix="adb")

    # ---------------------------------------------------------------- state
    def snapshot(self) -> list[Device]:
        with self._lock:
            return sorted(
                (Device(**{k: v for k, v in asdict(d).items()}) for d in self._devices.values()),
                key=lambda d: (not d.online, d.title.lower(), d.serial),
            )

    def get(self, serial: str) -> Device | None:
        with self._lock:
            return self._devices.get(serial)

    def _emit_devices(self):
        self.on_event("devices", self.snapshot())

    def _log(self, level: str, msg: str):
        self.on_event("log", (level, msg))

    def _dev_lock(self, serial: str) -> threading.Lock:
        with self._lock:
            return self._dev_locks.setdefault(serial, threading.Lock())

    # -------------------------------------------------------------- refresh
    def refresh(self) -> None:
        """Re-scan adb devices and update info for idle online devices."""
        if not self._refresh_lock.acquire(blocking=False):
            return
        try:
            try:
                found = adb.list_devices()
            except adb.AdbError as e:
                self._log("error", str(e))
                return
            seen = set()
            with self._lock:
                for info in found:
                    s = info["serial"]
                    seen.add(s)
                    dev = self._devices.get(s)
                    if dev is None:
                        dev = self._devices[s] = Device(serial=s, model=info["model"])
                        self._log("info", f"Device attached: {s} ({info['state']})")
                    elif dev.state != info["state"]:
                        self._log("info", f"{dev.title}: {dev.state} → {info['state']}")
                    dev.state = info["state"]
                    dev.transport = info["transport"]
                for s in list(self._devices):
                    if s not in seen:
                        self._log("warn", f"Device detached: {self._devices[s].title}")
                        del self._devices[s]
                targets = [d.serial for d in self._devices.values() if d.online and not d.busy]

            def fetch(serial):
                try:
                    return serial, adb.device_info(serial)
                except adb.AdbError:
                    return serial, None

            for serial, info in self._pool.map(fetch, targets):
                if not info:
                    continue
                with self._lock:
                    dev = self._devices.get(serial)
                    if dev and not dev.busy:
                        for k, v in info.items():
                            setattr(dev, k, v)
            self._emit_devices()
        finally:
            self._refresh_lock.release()

    # -------------------------------------------------------------- actions
    def perform(self, serial: str, action: str, delay: float | None = None,
                beep: bool = True, source: str = "gui") -> dict:
        action = action.lower()
        if action not in ACTIONS:
            return {"ok": False, "serial": serial, "action": action,
                    "error": f"unknown action, use one of {ACTIONS}"}
        dev = self.get(serial)
        if dev is None:
            return {"ok": False, "serial": serial, "action": action, "error": "device not found"}
        if not dev.online:
            return {"ok": False, "serial": serial, "action": action,
                    "error": f"device is {dev.state}"}

        started = time.monotonic()
        with self._dev_lock(serial):
            self._set_busy(serial, True, {"toggle": "Toggling…", "enable": "Enabling…",
                                          "disable": "Disabling…", "cycle": "Cycling…"}[action])
            try:
                ok, method, final = self._do(serial, action, delay)
                err = None if ok else method
            except adb.AdbError as e:
                ok, method, final, err = False, "", None, str(e)
            finally:
                self._set_busy(serial, False, "")

        result = {
            "ok": ok,
            "serial": serial,
            "device": dev.title,
            "action": action,
            "airplane": final,
            "method": method if ok else None,
            "error": err,
            "duration_ms": int((time.monotonic() - started) * 1000),
            "source": source,
        }
        with self._lock:
            d = self._devices.get(serial)
            if d:
                if final is not None:
                    d.airplane = final
                d.last_action, d.last_ok, d.last_time = action, ok, time.time()
                d.last_message = (f"Airplane {'ON' if final else 'OFF'}" if ok else (err or "failed"))
                if ok:
                    d.actions_ok += 1
                else:
                    d.actions_failed += 1
        self.on_event("action", {**result, "beep": beep})
        self._emit_devices()
        return result

    def _do(self, serial: str, action: str, delay: float | None):
        if action == "cycle":
            ok, method = adb.set_airplane(serial, True)
            if not ok:
                return False, method, adb.get_airplane(serial)
            self._log("info", f"{serial}: airplane ON, waiting {delay or self.cycle_delay:.1f}s")
            time.sleep(max(0.0, delay if delay is not None else self.cycle_delay))
            ok, method = adb.set_airplane(serial, False)
            return ok, method, adb.get_airplane(serial)
        if action == "toggle":
            current = adb.get_airplane(serial)
            if current is None:
                return False, "could not read airplane state", None
            target = not current
        else:
            target = action == "enable"
        ok, method = adb.set_airplane(serial, target)
        return ok, method, (target if ok else adb.get_airplane(serial))

    def _set_busy(self, serial: str, busy: bool, text: str):
        with self._lock:
            d = self._devices.get(serial)
            if d:
                d.busy, d.busy_text = busy, text
        self._emit_devices()

    def perform_many(self, serials: list[str] | None, action: str,
                     delay: float | None = None, source: str = "gui") -> dict:
        if serials is None:
            serials = [d.serial for d in self.snapshot() if d.online]
        if not serials:
            res = {"ok": False, "action": action, "results": [], "error": "no online devices"}
            self.on_event("batch", {**res, "beep": True})
            return res
        futures = [self._pool.submit(self.perform, s, action, delay, False, source) for s in serials]
        results = [f.result() for f in futures]
        res = {"ok": all(r["ok"] for r in results), "action": action,
               "succeeded": sum(r["ok"] for r in results), "total": len(results),
               "results": results}
        self.on_event("batch", {**res, "beep": True})
        return res

    def submit(self, fn, *args, **kwargs):
        return self._pool.submit(fn, *args, **kwargs)

    def shutdown(self):
        self._pool.shutdown(wait=False, cancel_futures=True)
