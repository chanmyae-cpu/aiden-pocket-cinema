"""Local USB Serial Bridge for AIDEN Cinema Studio (works in Brave, Chrome, Edge, Firefox).

Serves index.html on http://127.0.0.1:8765 and exposes CORS-enabled /api/* endpoints
that communicate directly with the ESP32 LittleFS Video Vault over USB serial at 921600 baud.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import threading
import time
import urllib.parse
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Optional

import serial
import serial.tools.list_ports

import flash_firmware

BAUD = 921600
REPO_ROOT = Path(__file__).resolve().parent.parent
INDEX_HTML = REPO_ROOT / "index.html"

serial_lock = threading.Lock()


def list_candidate_ports():
    ports = []
    default_port = None
    for p in serial.tools.list_ports.comports():
        info = {
            "device": p.device,
            "description": p.description or "",
            "hwid": p.hwid or "",
        }
        ports.append(info)
        hwid_u = info["hwid"].upper()
        desc_u = info["description"].upper()
        if default_port is None and ("10C4:EA60" in hwid_u or "CP210" in desc_u or "CH340" in desc_u or "CH343" in desc_u):
            default_port = p.device
    if default_port is None and ports:
        default_port = ports[0]["device"]
    return ports, default_port


def pick_port(requested: Optional[str]) -> str:
    ports, default_port = list_candidate_ports()
    if requested:
        return requested
    if default_port:
        return default_port
    raise RuntimeError("No serial COM port detected. Plug in your ESP32 via USB.")


def sanitize_filename(raw: str) -> str:
    base = (raw or "clip").strip()
    if base.startswith("/"):
        base = base[1:]
    if base.lower().endswith(".aidv"):
        base = base[:-5]
    clean = re.sub(r"[^a-zA-Z0-9_-]+", "_", base).strip("_").lower()[:20]
    return f"{clean or 'clip'}.aidv"


def open_esp32(port_name: str) -> serial.Serial:
    last_err = None
    for _ in range(4):
        try:
            s = serial.Serial()
            s.port = port_name
            s.baudrate = BAUD
            s.timeout = 0.45
            s.write_timeout = 0  # non-blocking overlapped WriteFile on Windows
            s.dtr = False
            s.rts = False
            s.open()
            return s
        except Exception as e:
            last_err = e
            time.sleep(0.35)
    raise RuntimeError(f"Could not open {port_name}: {last_err}")


def safe_write(s: serial.Serial, data: bytes, timeout_ms: int = 800) -> None:
    if not data:
        return
    s.write(data)
    if os.name == "nt" and getattr(s, "_overlapped_write", None) is not None:
        from serial import win32
        rc = win32.WaitForSingleObject(s._overlapped_write.hEvent, timeout_ms)
        if rc != 0:  # WAIT_OBJECT_0
            try:
                s.cancel_write()
            except Exception:
                pass
            raise TimeoutError("CP210x serial write timed out")


def serial_cmd(s: serial.Serial, cmd: str, expect_prefix: Optional[str] = None, timeout: float = 3.5) -> str:
    s.reset_input_buffer()
    safe_write(s, (cmd + "\n").encode("ascii"))
    deadline = time.time() + timeout
    while time.time() < deadline:
        raw = s.readline()
        if not raw:
            continue
        line = raw.decode("utf-8", "replace").strip()
        if not line:
            continue
        if expect_prefix is None or line.startswith(expect_prefix) or line.startswith("ERR "):
            return line
    raise TimeoutError(f"Timeout waiting for reply to {cmd}")


def ensure_ping(s: serial.Serial) -> None:
    for _ in range(3):
        try:
            if serial_cmd(s, "AIDV_PING", "AIDV_PONG", timeout=0.55) == "AIDV_PONG":
                return
        except (TimeoutError, serial.SerialTimeoutException):
            pass
    raise RuntimeError(
        "ESP32 opened on port, but AIDEN Pocket Cinema firmware is not installed yet. "
        "Click 'Flash Cinema Firmware' or run flash_firmware.bat."
    )


class StudioHandler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        print(f"[STUDIO] {self.address_string()} - {fmt % args}")

    def _cors(self):
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type, X-AIDEN-TOKEN")
        self.send_header("Access-Control-Allow-Private-Network", "true")

    def _send_json(self, payload: dict, status: int = 200):
        body = json.dumps(payload).encode("utf-8")
        self.send_response(status)
        self._cors()
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_OPTIONS(self):
        self.send_response(204)
        self._cors()
        self.end_headers()

    def do_GET(self):
        parsed = urllib.parse.urlparse(self.path)
        qs = urllib.parse.parse_qs(parsed.query)
        req_port = qs.get("port", [None])[0]

        if parsed.path in ("/", "/index.html", "/aiden_cinema_studio.html"):
            if not INDEX_HTML.exists():
                self._send_json({"ok": False, "error": "index.html missing"}, 404)
                return
            data = INDEX_HTML.read_bytes()
            self.send_response(200)
            self._cors()
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return

        if parsed.path == "/api/ports":
            ports, default_port = list_candidate_ports()
            self._send_json({"ok": True, "ports": ports, "default": default_port, "baud": BAUD})
            return

        if parsed.path == "/api/state":
            try:
                port_name = pick_port(req_port)
                with serial_lock:
                    s = open_esp32(port_name)
                    try:
                        ensure_ping(s)
                        raw = serial_cmd(s, "AIDV_STATE", "{", timeout=2.5)
                    finally:
                        s.close()
                st = json.loads(raw)
                st["port"] = port_name
                self._send_json(st)
            except Exception as e:
                self._send_json({"ok": False, "error": str(e)}, 500)
            return

        if parsed.path == "/api/info":
            try:
                port_name = pick_port(req_port)
                with serial_lock:
                    s = open_esp32(port_name)
                    try:
                        ensure_ping(s)
                        raw = serial_cmd(s, "AIDV_INFO", "{", timeout=3.0)
                    finally:
                        s.close()
                info = json.loads(raw)
                info["port"] = port_name
                self._send_json(info)
            except Exception as e:
                self._send_json({"ok": False, "error": str(e)}, 500)
            return

        self._send_json({"ok": False, "error": "not_found"}, 404)

    def do_POST(self):
        parsed = urllib.parse.urlparse(self.path)
        qs = urllib.parse.parse_qs(parsed.query)
        req_port = qs.get("port", [None])[0]
        raw_name = qs.get("name", [""])[0]

        if parsed.path == "/api/upload":
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if length < 32:
                    self._send_json({"ok": False, "error": "Payload too small"}, 400)
                    return
                blob = self.rfile.read(length)
                filename = sanitize_filename(raw_name)
                port_name = pick_port(req_port)

                t0 = time.time()
                with serial_lock:
                    s = open_esp32(port_name)
                    try:
                        ensure_ping(s)
                        begin_reply = serial_cmd(s, f"AIDV_BEGIN {filename} {len(blob)}", timeout=3.5)
                        if begin_reply != "READY":
                            raise RuntimeError(f"ESP32 rejected upload: {begin_reply}")

                        sent = 0
                        chunk_size = 1024
                        while sent < len(blob):
                            chunk = blob[sent : sent + chunk_size]
                            sum16 = sum(chunk) & 0xFFFF
                            acked = False
                            last_reply = ""
                            for _ in range(3):
                                s.reset_input_buffer()
                                safe_write(s, f"AIDV_CHUNK {len(chunk)} {sum16}\n".encode("ascii"))
                                safe_write(s, chunk, timeout_ms=1500)
                                last_reply = s.readline().decode("utf-8", "replace").strip()
                                if last_reply == "ACK":
                                    acked = True
                                    break
                            if not acked:
                                raise RuntimeError(f"Chunk failed at {sent}: {last_reply!r}")
                            sent += len(chunk)

                        end_reply = serial_cmd(s, "AIDV_END", "DONE", timeout=3.5)
                        if end_reply != "DONE":
                            raise RuntimeError(f"Upload finalize failed: {end_reply}")
                    finally:
                        s.close()

                elapsed = round(time.time() - t0, 2)
                self._send_json({
                    "ok": True,
                    "name": filename,
                    "bytes": len(blob),
                    "elapsed": elapsed,
                    "port": port_name,
                })
            except Exception as e:
                self._send_json({"ok": False, "error": str(e)}, 500)
            return

        if parsed.path == "/api/live":
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if length != 1024:
                    self._send_json({"ok": False, "error": "Expected 1024 bytes"}, 400)
                    return
                frame = self.rfile.read(1024)
                r = int(qs.get("r", ["0"])[0]) & 0xFF
                g = int(qs.get("g", ["0"])[0]) & 0xFF
                b = int(qs.get("b", ["0"])[0]) & 0xFF
                payload = frame + bytes([r, g, b])
                sum16 = sum(payload) & 0xFFFF
                port_name = pick_port(req_port)
                with serial_lock:
                    s = open_esp32(port_name)
                    try:
                        s.reset_input_buffer()
                        safe_write(s, f"AIDV_LIVE {sum16}\n".encode("ascii"))
                        safe_write(s, payload, timeout_ms=1000)
                        reply = s.readline().decode("utf-8", "replace").strip()
                    finally:
                        s.close()
                ok = (reply == "ACK")
                self._send_json({"ok": ok, "reply": reply}, 200 if ok else 500)
            except Exception as e:
                self._send_json({"ok": False, "error": str(e)}, 500)
            return

        if parsed.path == "/api/flash":
            try:
                port_name = pick_port(req_port)
                with serial_lock:
                    ok, used_port, output = flash_firmware.flash(port_name)
                if ok:
                    self._send_json({"ok": True, "port": used_port, "output": output[-1200:]})
                else:
                    self._send_json({"ok": False, "port": used_port, "error": output[-1200:]}, 500)
            except Exception as e:
                self._send_json({"ok": False, "error": str(e)}, 500)
            return

        if parsed.path == "/api/ctrl":
            try:
                action = qs.get("action", ["toggle"])[0]
                sec_raw = qs.get("sec", ["0"])[0]
                port_name = pick_port(req_port)
                with serial_lock:
                    s = open_esp32(port_name)
                    try:
                        ensure_ping(s)
                        raw = serial_cmd(s, f"AIDV_CTRL {action} {sec_raw}", "{", timeout=2.5)
                    finally:
                        s.close()
                st = json.loads(raw)
                st["port"] = port_name
                self._send_json(st)
            except Exception as e:
                self._send_json({"ok": False, "error": str(e)}, 500)
            return

        if parsed.path in ("/api/play", "/api/delete", "/api/wipe"):
            try:
                port_name = pick_port(req_port)
                with serial_lock:
                    s = open_esp32(port_name)
                    try:
                        ensure_ping(s)
                        if parsed.path == "/api/play":
                            cmd = f"AIDV_PLAY {sanitize_filename(raw_name)}"
                        elif parsed.path == "/api/delete":
                            cmd = f"AIDV_DEL {sanitize_filename(raw_name)}"
                        else:
                            cmd = "AIDV_WIPE"
                        reply = serial_cmd(s, cmd, expect_prefix="OK", timeout=3.0)
                    finally:
                        s.close()
                ok = (reply == "OK")
                self._send_json({"ok": ok, "reply": reply, "port": port_name}, 200 if ok else 500)
            except Exception as e:
                self._send_json({"ok": False, "error": str(e)}, 500)
            return

        self._send_json({"ok": False, "error": "not_found"}, 404)


def main():
    parser = argparse.ArgumentParser(description="AIDEN Cinema Studio Local USB Bridge")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--no-browser", action="store_true")
    args = parser.parse_args()

    url = f"http://{args.host}:{args.port}"
    server = ThreadingHTTPServer((args.host, args.port), StudioHandler)
    ports, default_port = list_candidate_ports()
    print(f"AIDEN Cinema Studio running at {url}")
    print(f"Detected serial ports: {[p['device'] for p in ports]} (default: {default_port})")
    if not args.no_browser:
        threading.Timer(0.6, lambda: webbrowser.open(url)).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopped.")


if __name__ == "__main__":
    main()
