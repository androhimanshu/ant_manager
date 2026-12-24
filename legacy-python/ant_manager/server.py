"""Built-in HTTP API that triggers airplane-mode actions."""
from __future__ import annotations

import hmac
import json
import socket
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, unquote, urlparse

from . import adb
from .manager import ACTIONS, DeviceManager

ENDPOINTS = {
    "GET  /api/health": "Server status",
    "GET  /api/devices": "List devices and airplane state",
    "POST /api/devices/{serial}/{toggle|enable|disable|cycle}": "Act on one device (?delay=sec for cycle, ?async=1)",
    "POST /api/all/{toggle|enable|disable|cycle}": "Act on all online devices in parallel",
    "POST /api/connect?address=ip:port": "adb connect a Wi-Fi device",
    "POST /api/disconnect?address=ip:port": "adb disconnect a Wi-Fi device",
}


def lan_ip() -> str:
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.connect(("10.255.255.255", 1))
            return s.getsockname()[0]
    except OSError:
        return "127.0.0.1"


class ApiServer:
    def __init__(self, manager: DeviceManager, host: str = "0.0.0.0", port: int = 8765,
                 api_key: str = "", on_request=None):
        self.manager = manager
        self.host, self.port, self.api_key = host, port, api_key
        self.on_request = on_request or (lambda *_: None)
        self._httpd: ThreadingHTTPServer | None = None
        self._thread: threading.Thread | None = None

    @property
    def running(self) -> bool:
        return self._httpd is not None

    @property
    def url(self) -> str:
        host = lan_ip() if self.host in ("0.0.0.0", "") else self.host
        return f"http://{host}:{self.port}"

    def start(self):
        if self._httpd:
            return
        server = self

        class Handler(BaseHTTPRequestHandler):
            server_version = "AntManager/1.0"

            def log_message(self, *_):
                pass

            def _send(self, code: int, body: dict):
                data = json.dumps(body, indent=2, default=str).encode()
                self.send_response(code)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(data)))
                self.send_header("Access-Control-Allow-Origin", "*")
                self.end_headers()
                self.wfile.write(data)

            def do_OPTIONS(self):
                self.send_response(204)
                self.send_header("Access-Control-Allow-Origin", "*")
                self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
                self.send_header("Access-Control-Allow-Headers", "Content-Type, X-API-Key")
                self.end_headers()

            def do_GET(self):
                self._route("GET")

            def do_POST(self):
                self._route("POST")

            def _route(self, method: str):
                url = urlparse(self.path)
                q = {k: v[-1] for k, v in parse_qs(url.query).items()}
                if method == "POST" and int(self.headers.get("Content-Length") or 0):
                    try:
                        body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                        if isinstance(body, dict):
                            q.update({k: str(v) for k, v in body.items()})
                    except (ValueError, KeyError):
                        pass
                parts = [unquote(p) for p in url.path.split("/") if p]
                client = self.client_address[0]

                if server.api_key:
                    given = self.headers.get("X-API-Key") or q.get("key", "")
                    if not hmac.compare_digest(given, server.api_key):
                        server.on_request(client, method, url.path, 401)
                        return self._send(401, {"ok": False, "error": "invalid or missing API key"})

                code, body = self._dispatch(method, parts, q, client)
                server.on_request(client, method, url.path, code)
                self._send(code, body)

            def _dispatch(self, method, parts, q, client):
                m = server.manager
                src = f"api:{client}"
                delay = float(q["delay"]) if q.get("delay") else None
                is_async = q.get("async") in ("1", "true", "yes")

                if parts in ([], ["api"]):
                    return 200, {"name": "Ant Manager", "endpoints": ENDPOINTS}
                if parts == ["api", "health"]:
                    return 200, {"ok": True, "devices": len(m.snapshot())}
                if parts == ["api", "devices"]:
                    return 200, {"ok": True, "devices": [d.to_dict() for d in m.snapshot()]}

                if len(parts) == 4 and parts[:2] == ["api", "devices"] and parts[3] in ACTIONS:
                    serial, action = parts[2], parts[3]
                    if m.get(serial) is None:
                        m.refresh()
                    if is_async:
                        m.submit(m.perform, serial, action, delay, True, src)
                        return 202, {"ok": True, "queued": True, "serial": serial, "action": action}
                    res = m.perform(serial, action, delay, True, src)
                    return (200 if res["ok"] else 404 if res.get("error") == "device not found"
                            else 409 if "device is" in (res.get("error") or "") else 500), res

                if len(parts) == 3 and parts[:2] == ["api", "all"] and parts[2] in ACTIONS:
                    serials = [s.strip() for s in q["serials"].split(",")] if q.get("serials") else None
                    if is_async:
                        m.submit(m.perform_many, serials, parts[2], delay, src)
                        return 202, {"ok": True, "queued": True, "action": parts[2]}
                    res = m.perform_many(serials, parts[2], delay, src)
                    return (200 if res["ok"] else 500), res

                if len(parts) == 2 and parts[0] == "api" and parts[1] in ("connect", "disconnect"):
                    addr = q.get("address", "")
                    if not addr:
                        return 400, {"ok": False, "error": "address is required"}
                    fn = adb.connect if parts[1] == "connect" else adb.disconnect
                    ok, msg = fn(addr)
                    m.submit(m.refresh)
                    return (200 if ok else 500), {"ok": ok, "message": msg}

                return 404, {"ok": False, "error": "not found", "endpoints": ENDPOINTS}

        ThreadingHTTPServer.allow_reuse_address = True
        self._httpd = ThreadingHTTPServer((self.host, self.port), Handler)
        self._httpd.daemon_threads = True
        self._thread = threading.Thread(target=self._httpd.serve_forever, daemon=True,
                                        name="api-server")
        self._thread.start()

    def stop(self):
        if self._httpd:
            self._httpd.shutdown()
            self._httpd.server_close()
            self._httpd = None
