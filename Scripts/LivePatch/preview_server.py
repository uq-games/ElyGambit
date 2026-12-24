"""Read-only, loopback-only distribution of offline-approved title releases."""
from __future__ import annotations

from dataclasses import dataclass
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import hashlib
import os
import sys
import threading

import livepatch as lp

HOST, PORT = "127.0.0.1", 18759
STAR, REUSE, RESET = "star", "reuse", "reset"
NAMES = {STAR: "星海棋局 · 8 点", REUSE: "星海棋局 · 6 点", RESET: "庭院 · 6 点"}


@dataclass(frozen=True)
class Offer:
    revision: int
    mode: str
    body: bytes


def locations() -> tuple[Path, Path, Path]:
    if getattr(sys, "frozen", False):
        root = Path(sys._MEIPASS)
        return root / "Starfall", root / "Preview", root / "01-courtyard.png"
    return Path(__file__).parent / "Starfall", lp.LEGACY / "Preview", lp.ROOT / "Docs/Showcase/01-courtyard.png"


class Catalog:
    def __init__(self, folder: Path, pins: Path):
        key = (pins / "manifest.pub").read_text("ascii")
        lp.decode(key, 32)
        if lp.verify((pins / "base.json").read_bytes(), key) != lp.payload(0, None):
            raise ValueError("演示基线有误")
        self.id = hashlib.sha256(key.encode()).hexdigest()[:16]
        self.png = (folder / "Starfall.png").read_bytes()
        art = lp.artwork(self.png)
        self.image_path = "/images/" + art[0] + ".png"
        self.offers: dict[int, Offer] = {}
        for body in (folder / "offers.jsonl").read_bytes().splitlines():
            entry = lp.verify(body, key)
            number = entry["revision"]
            modes = {lp.canonical(lp.payload(number, 8, art)): STAR,
                     lp.canonical(lp.payload(number, 6, art)): REUSE,
                     lp.canonical(lp.payload(number, 6)): RESET}
            mode = modes.get(lp.canonical(entry))
            if not mode or number != len(self.offers) + 1:
                raise ValueError("演示清单顺序或图片摘要有误")
            self.offers[number] = Offer(number, mode, body)
        if {offer.mode for offer in self.offers.values()} != set(NAMES):
            raise ValueError("缺少预签发的活动版本")


@dataclass
class Traffic:
    manifests: int = 0
    images: int = 0
    image_bytes: int = 0
    last_request: float = 0


class Publication:
    """One atomically persisted pointer. The player has neither a write endpoint nor a signing key."""
    def __init__(self, catalog: Catalog, state: Path | None = None):
        self.catalog = catalog
        self.path = state or Path(os.environ.get("LOCALAPPDATA", Path.home())) / "ElyGambitPublisher" / catalog.id / "active"
        self.lock = threading.Lock()
        self.traffic = Traffic()
        self.current = None
        if self.path.is_file():
            self.current = catalog.offers.get(int(self.path.read_text("ascii")))
            if self.current is None:
                raise ValueError("发布进度与当前演示包不一致")

    def publish(self, mode: str) -> Offer:
        with self.lock:
            last = self.current.revision if self.current else 0
            for item in self.catalog.offers.values():
                if item.revision > last and item.mode == mode:
                    lp.save(self.path, str(item.revision).encode("ascii"))
                    self.current = item
                    self.traffic = Traffic(last_request=self.traffic.last_request)
                    return item
            raise ValueError("本组预签版本已用完，请使用新签发的配套演示包。")

    def response(self, path: str) -> tuple[int, str, bytes, Offer | None]:
        with self.lock:
            item = self.current
            if path == "/manifest.json":
                return (200 if item else 204, "application/json", item.body if item else b"", item)
            if path == self.catalog.image_path and item and item.mode != RESET:
                return 200, "image/png", self.catalog.png, item
            return 404, "text/plain", b"", None


def listen(publication: Publication, port: int = PORT) -> ThreadingHTTPServer:
    import time

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_GET(self):
            status, kind, data, item = publication.response(self.path)
            self.send_response(status)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            try:
                self.wfile.write(data)
            except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError):
                return
            if status not in (200, 204):
                return
            with publication.lock:
                if publication.current is item:
                    stats = publication.traffic
                    stats.last_request = time.monotonic()
                    if kind == "image/png":
                        stats.images += 1
                        stats.image_bytes += len(data)
                    else:
                        stats.manifests += 1

    return ThreadingHTTPServer((HOST, port), Handler)
