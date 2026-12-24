#!/usr/bin/env python3
"""Ant Manager — launch the dashboard, or `--headless` for server-only mode."""
import argparse
import signal
import sys
import threading

from ant_manager import sound
from ant_manager.config import Config


def headless(cfg: Config) -> int:
    from ant_manager.manager import DeviceManager
    from ant_manager.server import ApiServer

    def on_event(kind, p):
        if kind == "log":
            print(f"[{p[0]}] {p[1]}", flush=True)
        elif kind == "action":
            print(f"[{'ok' if p['ok'] else 'error'}] {p['serial']} {p['action']} -> "
                  f"airplane={p['airplane']} {p.get('error') or ''}", flush=True)
            if p.get("beep") and cfg.sound:
                sound.success() if p["ok"] else sound.failure()
        elif kind == "batch" and cfg.sound:
            sound.success() if p["ok"] else sound.failure()

    mgr = DeviceManager(on_event, cfg.cycle_delay)
    srv = ApiServer(mgr, cfg.host, cfg.port, cfg.api_key,
                    on_request=lambda c, m, path, code: print(f"[api] {c} {m} {path} -> {code}", flush=True))
    mgr.refresh()
    srv.start()
    print(f"Ant Manager API listening on {srv.url}", flush=True)
    stop = threading.Event()
    signal.signal(signal.SIGINT, lambda *_: stop.set())
    signal.signal(signal.SIGTERM, lambda *_: stop.set())
    while not stop.wait(cfg.poll_interval):
        mgr.refresh()
    srv.stop()
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--headless", action="store_true", help="run the API server without the GUI")
    ap.add_argument("--port", type=int, help="override API port")
    ap.add_argument("--host", help="override bind address")
    ap.add_argument("--api-key", help="override API key")
    args = ap.parse_args()
    cfg = Config.load()
    if args.headless:
        cfg.port = args.port or cfg.port
        cfg.host = args.host or cfg.host
        cfg.api_key = args.api_key if args.api_key is not None else cfg.api_key
        return headless(cfg)
    from ant_manager.gui import run_gui
    return run_gui()


if __name__ == "__main__":
    sys.exit(main())
