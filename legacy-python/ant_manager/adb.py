"""Thin wrapper around the `adb` command-line tool."""
from __future__ import annotations

import shutil
import subprocess
import time

ADB = shutil.which("adb") or "adb"
_SEP = "__ANT_SEP__"


class AdbError(Exception):
    pass


def run(args: list[str], serial: str | None = None, timeout: float = 15) -> tuple[int, str, str]:
    cmd = [ADB]
    if serial:
        cmd += ["-s", serial]
    cmd += args
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    except FileNotFoundError as e:
        raise AdbError("adb not found — install android-tools / platform-tools") from e
    except subprocess.TimeoutExpired as e:
        raise AdbError(f"adb timed out: {' '.join(args)}") from e
    return p.returncode, p.stdout.strip(), p.stderr.strip()


def shell(serial: str, command: str, timeout: float = 15) -> tuple[int, str, str]:
    return run(["shell", command], serial=serial, timeout=timeout)


def list_devices() -> list[dict]:
    """Return devices from `adb devices -l`."""
    rc, out, err = run(["devices", "-l"])
    if rc != 0:
        raise AdbError(err or out or "adb devices failed")
    devices = []
    for line in out.splitlines():
        line = line.strip()
        if not line or line.startswith("*") or line.startswith("List of devices"):
            continue
        parts = line.split()
        if len(parts) < 2:
            continue
        serial, state = parts[0], parts[1]
        if state == "no":  # "no permissions (...)"
            state = "no permissions"
        extras = dict(p.split(":", 1) for p in parts[2:] if ":" in p)
        wireless = ":" in serial or serial.startswith("adb-") or "._adb-tls" in serial
        devices.append({
            "serial": serial,
            "state": state,
            "model": extras.get("model", "").replace("_", " "),
            "transport": "wifi" if wireless else "usb",
        })
    return devices


def device_info(serial: str) -> dict:
    """Fetch model/version/battery/airplane state in one shell round-trip."""
    script = f"; echo {_SEP}; ".join([
        "getprop ro.product.manufacturer",
        "getprop ro.product.model",
        "getprop ro.build.version.release",
        "getprop ro.build.version.sdk",
        "settings get global airplane_mode_on",
        "dumpsys battery 2>/dev/null | grep -m1 ' level:'",
        "dumpsys battery 2>/dev/null | grep -m1 -E 'AC powered: true|USB powered: true|Wireless powered: true'",
    ])
    rc, out, err = shell(serial, script, timeout=10)
    if rc != 0 and not out:
        raise AdbError(err or "shell failed")
    f = [x.strip() for x in out.split(_SEP)]
    f += [""] * (7 - len(f))
    battery = None
    if ":" in f[5]:
        try:
            battery = int(f[5].split(":", 1)[1].strip())
        except ValueError:
            pass
    return {
        "manufacturer": f[0].title(),
        "model": f[1],
        "android": f[2],
        "sdk": int(f[3]) if f[3].isdigit() else 0,
        "airplane": _parse_airplane(f[4]),
        "battery": battery,
        "charging": bool(f[6]),
    }


def _parse_airplane(value: str) -> bool | None:
    value = value.strip()
    if value == "1":
        return True
    if value == "0":
        return False
    return None


def get_airplane(serial: str) -> bool | None:
    _, out, _ = shell(serial, "settings get global airplane_mode_on", timeout=8)
    return _parse_airplane(out)


def _wait_for(serial: str, target: bool, timeout: float = 3.0) -> bool:
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if get_airplane(serial) == target:
            return True
        time.sleep(0.3)
    return False


def set_airplane(serial: str, on: bool) -> tuple[bool, str]:
    """Set airplane mode with `cmd connectivity airplane-mode` (Android 10+).
    Returns (verified, method_or_error)."""
    word = "enable" if on else "disable"
    _, out, err = shell(serial, f"cmd connectivity airplane-mode {word}", timeout=10)
    if _wait_for(serial, on):
        return True, "cmd connectivity"
    detail = (out or err).splitlines()[0] if (out or err) else "state did not change"
    return False, f"cmd connectivity airplane-mode {word} failed: {detail} (requires Android 10+)"


def connect(address: str) -> tuple[bool, str]:
    if ":" not in address:
        address += ":5555"
    rc, out, err = run(["connect", address], timeout=12)
    msg = out or err
    ok = rc == 0 and ("connected" in msg) and ("cannot" not in msg) and ("failed" not in msg)
    return ok, msg


def disconnect(address: str) -> tuple[bool, str]:
    rc, out, err = run(["disconnect", address], timeout=8)
    return rc == 0, out or err
