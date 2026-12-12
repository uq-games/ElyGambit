"""Separate local operator console. HTTP is read-only. Only the operator publishes."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import queue
import re
import sys
import threading
import time

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from distribution import PORT, describe, read_pack, verify_manifest
from format_eg import atomic, encode, require, sha

ROOT = Path(sys.executable if getattr(sys, "frozen", False) else __file__).resolve().parent


def initialize(root):
    require(not (root / "releases").exists(), "不能在公开发布台初始化签名密钥")
    root.mkdir(parents=True, exist_ok=True)
    private = root / "signing.key"
    if not private.exists():
        with private.open("xb") as stream:
            stream.write(Ed25519PrivateKey.generate().private_bytes_raw())
    key = Ed25519PrivateKey.from_private_bytes(private.read_bytes())
    atomic(root / "public.bin", key.public_key().public_bytes_raw())


def signed_content(root, number):
    blob = read_pack(root / "editions", number)
    info = describe(blob, number)
    signer = Ed25519PrivateKey.from_private_bytes((root / "signing.key").read_bytes())
    manifest = encode(dict(release=info, signature=signer.sign(encode(info)).hex()))
    verify_manifest(manifest, (root / "public.bin").read_bytes())
    return manifest, info, blob


def export_public(root, output):
    """Export only immutable signed content into a new, separate directory."""
    output.mkdir(parents=True, exist_ok=False)
    atomic(output / "public.bin", (root / "public.bin").read_bytes())
    for version in (1, 2, 3):
        manifest, info, blob = signed_content(root, version)
        atomic(output / "objects" / info["sha256"], blob)
        atomic(output / "releases" / f"{version}.json", manifest)
    publish(output, 1)


def publish(root, number):
    require(type(number) is int and 1 <= number <= 999, "无效版本")
    if (root / "releases").is_dir():
        manifest = (root / "releases" / f"{number}.json").read_bytes()
        info = verify_manifest(manifest, (root / "public.bin").read_bytes())
        blob = (root / "objects" / info["sha256"]).read_bytes()
        require(describe(blob, number) == info, "发布内容与签名不符")
    else:
        manifest, info, blob = signed_content(root, number)
        atomic(root / "objects" / info["sha256"], blob)
    atomic(root / "channel.json", manifest)
    return info


class ContentServer(ThreadingHTTPServer):
    def __init__(self, root, port=PORT, rate=0):
        self.root, self.rate = root, rate
        self.events = queue.SimpleQueue()
        super().__init__(("127.0.0.1", port), Handler)

    def event(self, message):
        line = time.strftime("%H:%M:%S") + "    " + message
        self.events.put(line)
        with (self.root / "delivery.log").open("a", encoding="utf8") as f:
            print(line, file=f)


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        try:
            if self.path == "/channel":
                raw = (self.server.root / "channel.json").read_bytes()
                tag = '"' + sha(raw) + '"'
                if self.headers.get("If-None-Match") == tag:
                    self.send_response(304)
                    self.send_header("ETag", tag)
                    self.end_headers()
                    return
                self.send_response(200)
                self.send_header("ETag", tag)
                self.send_header("Content-Length", str(len(raw)))
                self.send_header("Content-Type", "application/json")
                self.end_headers()
                self.wfile.write(raw)
                self.server.event("客户端检查更新    仅发送签名清单")
                return
            match = re.fullmatch(r"/objects/([0-9a-f]{64})", self.path)
            if not match:
                return self.send_error(404)
            digest = match[1]
            blob = (self.server.root / "objects" / digest).read_bytes()
            pos = 0
            if "Range" in self.headers:
                start = re.fullmatch(r"bytes=(\d{1,8})-", self.headers["Range"])
                if not start or int(start[1]) >= len(blob):
                    return self.send_error(416)
                pos = int(start[1])
            self.send_response(206 if pos else 200)
            self.send_header("Accept-Ranges", "bytes")
            if pos:
                self.send_header("Content-Range", f"bytes {pos}-{len(blob)-1}/{len(blob)}")
            self.send_header("Content-Length", str(len(blob)-pos))
            self.send_header("Content-Type", "application/octet-stream")
            self.end_headers()
            self.server.event(f"请求 {digest[:8]}    从 {pos:,} B 开始")
            for offset in range(pos, len(blob), 4096):
                piece = blob[offset:offset+4096]
                self.wfile.write(piece)
                if self.server.rate:
                    time.sleep(len(piece) / self.server.rate)
            self.server.event(f"已发送 {len(blob)-pos:,} B    {digest[:8]}")
        except FileNotFoundError:
            self.send_error(404)
        except ConnectionError:
            self.server.event("连接中断，保留续传支持")


def console(server):
    import tkinter as tk
    from tkinter import messagebox
    root = tk.Tk()
    root.title("往世之弈  ·  内容发布台")
    root.geometry("650x560")
    root.resizable(False, False)
    bg, paper, dim, mint = "#16192a", "#f5f3fe", "#a6aec8", "#91ecd3"
    root.configure(bg=bg)
    root.option_add("*Font", "{Microsoft YaHei UI} 11")
    def label(text, x, y, color=paper, size=11):
        w = tk.Label(root, text=text, fg=color, bg=bg, font=("Microsoft YaHei UI", size))
        w.place(x=x, y=y)
        return w
    label("往世之弈   /   内容发布台", 28, 24, paper, 17)
    label("●   本机服务运行中", 460, 34, mint, 10)
    label("当前发布", 29, 92, dim)
    active = label("", 126, 81, mint, 19)
    info = label("", 30, 138, dim, 10)
    label("发布后，玩家可在主菜单确认更新。已开始的对局保持原规则。", 29, 177, paper, 10)
    buttons = []
    def refresh():
        doc = verify_manifest((ROOT/"channel.json").read_bytes(), (ROOT/"public.bin").read_bytes())
        v = doc["version"]
        active.config(text=f"Ver. {v}.0")
        info.config(text=f'{doc["size"]:,} B     /     SHA-256    {doc["sha256"][:18]}…     /     已签名')
        for i, b in enumerate(buttons, 1):
            b.config(bg=mint if v == i else "#343852", fg=bg if v == i else paper)
    def push(number):
        try:
            doc = publish(ROOT, number)
            refresh()
            server.event(f'发布 Ver. {number}.0    {doc["sha256"][:8]}')
        except Exception as exc:
            messagebox.showerror("未发布", str(exc))
    for i in range(1, 4):
        title = f"发布 {i}.0"
        b = tk.Button(root, text=title, command=lambda v=i: push(v), bd=0, cursor="hand2", activebackground="#c5fdf0")
        b.place(x=30+(i-1)*200, y=221, width=187, height=54)
        buttons.append(b)
    limit = tk.BooleanVar(value=bool(server.rate))
    tk.Checkbutton(root, text="限制传输速度至 32 KB/s，便于观察下载和续传", variable=limit, bg=bg,
                   activebackground=bg, activeforeground=paper, selectcolor=bg, fg=dim, bd=0,
                   command=lambda: setattr(server, "rate", 32768 if limit.get() else 0)).place(x=28, y=293)
    label("传输记录", 28, 346)
    box = tk.Listbox(root, bg="#0f1220", fg=dim, highlightthickness=0, borderwidth=0, font=("Microsoft YaHei UI", 10))
    box.place(x=30,y=385,width=587,height=145)
    def tick():
        while not server.events.empty():
            box.insert(tk.END, "  " + server.events.get())
            if box.size() > 100:
                box.delete(0)
            box.see(tk.END)
        root.after(250, tick)
    refresh()
    tick()
    root.mainloop()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--init", action="store_true")
    parser.add_argument("--publish", type=int)
    parser.add_argument("--export", type=Path, help="Export a public server to a new directory")
    parser.add_argument("--serve", action="store_true")
    args = parser.parse_args()
    if args.init:
        initialize(ROOT)
    if args.publish:
        publish(ROOT, args.publish)
    if args.export:
        export_public(ROOT, args.export)
    if (args.init or args.publish or args.export) and not args.serve:
        return
    with ContentServer(ROOT, rate=0 if args.serve else 32768) as server:
        if args.serve:
            server.serve_forever()
        else:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                console(server)
            finally:
                server.shutdown()


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        if not getattr(sys, "frozen", False):
            raise
        import ctypes
        ctypes.windll.user32.MessageBoxW(None, str(exc), "内容发布台启动失败", 16)
        sys.exit(1)
