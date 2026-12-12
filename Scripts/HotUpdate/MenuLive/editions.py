"""Player bootstrap. The only shipped content descriptor is the native V1 baseline."""
import argparse
import http.client
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import secrets
import subprocess
import sys
import threading
import time

from cryptography.exceptions import InvalidSignature
from distribution import PORT, describe, read_pack, unpack, verify_manifest
from format_eg import atomic, require, sha

ROOT = Path(sys.executable if getattr(sys, "frozen", False) else __file__).resolve().parent
ASSETS = Path(getattr(sys, "_MEIPASS", ROOT))
ERRORS = (ValueError, KeyError, TypeError, OSError, InvalidSignature, http.client.HTTPException)


class Installer:
    def __init__(self, cache, public, baseline, port=PORT):
        self.port, self.public, self.cache = port, public, cache
        cache.mkdir(parents=True, exist_ok=True)
        self.token = secrets.token_hex(16)
        self.lock = threading.RLock()
        self.stop = threading.Event()
        self.phase, self.received, self.etag = "idle", 0, ""
        self.wanted = self.staged = None
        self.active = (describe(baseline, 1), baseline)
        self.pointer = cache / "installed.json"
        if self.pointer.exists():
            try:
                data = verify_manifest(self.pointer.read_bytes(), public)
                self.active = self.load(data)
            except ERRORS:
                self.log("invalid cache, using native baseline")
        self.log("start v%d" % self.active[0]["version"])

    def log(self, message):
        with (self.cache / "install.log").open("a", encoding="utf8") as f:
            print(time.strftime("%Y-%m-%d %H:%M:%S"), message, file=f)

    def load(self, doc):
        raw = (self.cache / doc["sha256"]).read_bytes()
        require(len(raw) == doc["size"] and sha(raw) == doc["sha256"], "包校验失败")
        unpack(raw, doc["version"])
        return doc, raw

    def request(self, path, headers):
        conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=4)
        try:
            conn.request("GET", path, headers=headers)
            return conn.getresponse()
        finally:
            conn.close()  # HTTP/1.0 response keeps its own file reference.

    def check(self):
        with self.request("/channel", {"If-None-Match": self.etag}) as res:
            if res.status == 304:
                return
            require(res.status == 200, "获取清单失败")
            signed = res.read(2049)
            doc = verify_manifest(signed, self.public)
            with self.lock:
                if self.phase in ("downloading", "staged"):
                    return
                self.etag = res.getheader("ETag", "")
                self.wanted = doc, signed
                self.phase = "idle" if doc["sha256"] == self.active[0]["sha256"] else "available"
                self.received = 0
                self.log(f'checked v{doc["version"]} manifest={len(signed)} status={self.phase}')

    def download(self):
        doc, _ = self.wanted
        digest, size = doc["sha256"], doc["size"]
        final = self.cache / digest
        partial = self.cache / (digest + ".partial")
        if final.is_file() and sha(final.read_bytes()) == digest:
            return self.load(doc)
        start = partial.stat().st_size if partial.exists() else 0
        if start >= size:
            start = 0
        with self.request("/objects/" + digest, {"Range": f"bytes={start}-"} if start else {}) as res:
            if res.status == 200:
                start = 0
            else:
                require(res.status == 206 and start > 0 and
                        res.getheader("Content-Range") == f"bytes {start}-{size-1}/{size}", "续传范围错误")
            require(res.getheader("Content-Length") == str(size-start), "包大小错误")
            self.log(f'GET v{doc["version"]} HTTP {res.status} offset={start} size={size}')
            self.received = start
            with partial.open("ab" if start else "wb") as stream:
                while self.received < size:
                    chunk = res.read(min(4096, size-self.received))
                    require(chunk, "下载中断")
                    with self.lock:
                        if self.phase != "downloading" or self.stop.is_set():
                            return None
                        stream.write(chunk)
                        self.received += len(chunk)
                stream.flush()
                os.fsync(stream.fileno())
        raw = partial.read_bytes()
        if sha(raw) != digest:
            partial.unlink(missing_ok=True)
            raise ValueError("摘要不符")
        unpack(raw, doc["version"])
        os.replace(partial, final)
        return doc, raw

    def step(self):
        if self.phase == "downloading":
            try:
                ready = self.download()
                with self.lock:
                    if ready and self.phase == "downloading":
                        self.staged, self.phase = ready, "staged"
                        self.log("verified " + ready[0]["sha256"])
            except ERRORS as exc:
                with self.lock:
                    if self.phase == "downloading":
                        self.phase = "error"
                    self.log("download failed " + type(exc).__name__)
        elif self.phase != "staged":
            try:
                self.check()
            except ERRORS:
                pass  # An unreachable or unsigned channel cannot replace installed content.

    def work(self):
        while not self.stop.is_set():
            self.step()
            self.stop.wait(.35 if self.phase == "downloading" else 1)

    def command(self, op, digest):
        with self.lock:
            if not self.wanted or self.wanted[0]["sha256"] != digest:
                return
            if op == "install" and self.phase in ("available", "paused", "error"):
                self.phase = "downloading"
            elif op == "pause" and self.phase == "downloading":
                self.phase = "paused"
                self.log(f"paused at {self.received}")
            elif op in ("accept", "reject") and self.phase == "staged":
                if op == "accept":
                    atomic(self.pointer, self.wanted[1])
                    self.active, self.phase = self.staged, "idle"
                    self.log(f'committed v{self.active[0]["version"]} after UE validation')
                else:
                    self.phase = "error"
                    self.log("UE rejected candidate")
                self.staged = None

    def packet(self, current):
        with self.lock:
            doc, blob = self.staged or self.active
            target = self.wanted[0] if self.wanted else doc
            headers = {"X-EG-State": self.phase, "X-EG-Offer": target["sha256"],
                       "X-EG-Version": str(target["version"]), "X-EG-Size": str(target["size"]),
                       "X-EG-Received": str(self.received), "ETag": doc["sha256"]}
            if current == doc["sha256"]:
                return headers, b""
            layout, art, crc = unpack(blob, doc["version"])
            headers.update({"X-EG-Layout": layout, "X-EG-CRC": crc})
            return headers, art


class Bridge(BaseHTTPRequestHandler):
    """Per-launch private UE IPC. No endpoint can choose a version or arbitrary path."""
    def log_message(self, *args):
        pass

    def do_GET(self):
        self.reply(False)

    def do_POST(self):
        self.reply(True)

    def reply(self, post):
        app = self.server.installer
        if not secrets.compare_digest(self.headers.get("X-EG-Client", ""), app.token) or self.headers.get("Origin"):
            return self.send_error(403)
        if post:
            op, _, digest = self.path[1:].partition("/")
            if op not in ("install", "pause", "accept", "reject"):
                return self.send_error(404)
            try:
                app.command(op, digest)
            except OSError:
                return self.send_error(503)
        elif self.path != "/menu":
            return self.send_error(404)
        headers, body = app.packet(self.headers.get("If-None-Match"))
        self.send_response(200 if body else 204)
        for name, value in headers.items():
            self.send_header(name, value)
        self.send_header("Cache-Control", "no-store")
        if body:
            self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if body:
            try:
                self.wfile.write(body)
            except ConnectionError:
                pass


def launch(game, port, token):
    import ctypes
    frozen = getattr(sys, "frozen", False) and os.name == "nt"
    if frozen:
        directory = ctypes.WinDLL("kernel32", use_last_error=True).SetDllDirectoryW
        directory.argtypes = [ctypes.c_wchar_p]
        if not directory(None):
            raise ctypes.WinError(ctypes.get_last_error())
    try:
        return subprocess.Popen([str(game), "-EGMenuLive", f"-EGPort={port}", f"-EGSession={token}", "-windowed", "-ResX=1280", "-ResY=720"],
                                cwd=game.parent)
    finally:
        if frozen:
            directory(sys._MEIPASS)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--game", type=Path, default=ROOT/"Game"/"ElyGambit.exe")
    args = parser.parse_args()
    folder = sha(str(ROOT).lower().encode())[:16]
    cache = Path(os.environ["LOCALAPPDATA"]) / "ElyGambit" / "ContentUpdates" / folder
    # Windows holds this lock until process exit, including abnormal termination.
    import msvcrt
    cache.mkdir(parents=True, exist_ok=True)
    lock_file = (cache / "player.lock").open("a+b")
    lock_file.seek(0)
    try:
        msvcrt.locking(lock_file.fileno(), msvcrt.LK_NBLCK, 1)
    except OSError as exc:
        raise RuntimeError("该目录下的游戏已在运行") from exc
    key = ASSETS / "public.bin" if getattr(sys, "frozen", False) else ROOT / "public.bin"
    app = Installer(cache, key.read_bytes(), read_pack(ASSETS/"editions", 1))
    with ThreadingHTTPServer(("127.0.0.1", 0), Bridge) as bridge:
        bridge.installer = app
        threading.Thread(target=bridge.serve_forever, daemon=True).start()
        worker = threading.Thread(target=app.work, daemon=True)
        worker.start()
        try:
            return launch(args.game.resolve(), bridge.server_port, app.token).wait()
        finally:
            app.stop.set()
            bridge.shutdown()
            worker.join(timeout=5)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        if not getattr(sys, "frozen", False):
            raise
        import ctypes
        ctypes.windll.user32.MessageBoxW(None, str(exc), "往世之弈", 16)
        sys.exit(1)
