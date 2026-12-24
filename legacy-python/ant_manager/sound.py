"""Generated beep sounds, played through PipeWire / PulseAudio / ALSA."""
from __future__ import annotations

import math
import os
import shutil
import struct
import subprocess
import tempfile
import threading
import wave

RATE = 44100
_dir = os.path.join(tempfile.gettempdir(), f"ant_manager_{os.getuid()}")
_player = next(
    ([p, *args] for p, args in (("pw-play", []), ("paplay", []), ("aplay", ["-q"]))
     if shutil.which(p)),
    None,
)
_lock = threading.Lock()


def _tone(freqs_ms: list[tuple[float, int]], volume: float = 0.45) -> bytes:
    frames = bytearray()
    for freq, ms in freqs_ms:
        n = int(RATE * ms / 1000)
        attack = int(RATE * 0.006)
        for i in range(n):
            env = min(1.0, i / attack) * min(1.0, (n - i) / (RATE * 0.03))
            s = 0.0 if freq <= 0 else math.sin(2 * math.pi * freq * i / RATE)
            s += 0.0 if freq <= 0 else 0.25 * math.sin(4 * math.pi * freq * i / RATE)
            frames += struct.pack("<h", int(32767 * volume * env * s / 1.25))
    return bytes(frames)


SOUNDS = {
    "success": [(880, 90), (0, 25), (1320, 140)],
    "failure": [(330, 160), (0, 60), (247, 260)],
    "info": [(1046, 60)],
}


def _path(name: str) -> str:
    path = os.path.join(_dir, f"{name}.wav")
    if not os.path.exists(path):
        os.makedirs(_dir, exist_ok=True)
        with wave.open(path, "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes(_tone(SOUNDS[name]))
    return path


def available() -> bool:
    return _player is not None


def play(name: str = "success") -> None:
    """Play a sound without blocking the caller."""
    if not _player:
        print("\a", end="", flush=True)
        return

    def worker():
        with _lock:  # don't let overlapping beeps turn into noise
            try:
                subprocess.run([*_player, _path(name)], timeout=5,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            except Exception:
                pass

    threading.Thread(target=worker, daemon=True).start()


def success():
    play("success")


def failure():
    play("failure")
