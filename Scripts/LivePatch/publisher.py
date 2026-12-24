"""Local title update preview. The service only serves signed releases selected in this window."""
from __future__ import annotations

from pathlib import Path
import subprocess
import sys
import threading
import time
import tkinter as tk
from tkinter import messagebox

from PIL import Image, ImageTk

from preview_server import Catalog, Publication, listen, locations, NAMES, PORT, RESET, REUSE, STAR

BG = "#0b1223"
SURFACE = "#151f36"
LINE = "#2a3852"
MUTED = "#a3b3cf"
BRIGHT = "#f4f7ff"
ACCENT = "#edb9d9"
MINT = "#76e1cc"


def font(size=14, bold=False):
    return ("Microsoft YaHei UI", -size, "bold" if bold else "normal")


def label(parent, text="", size=14, color=BRIGHT, bold=False):
    return tk.Label(parent, text=text, anchor="w", justify="left", fg=color,
                    bg=parent["bg"], font=font(size, bold), bd=0, padx=0, pady=0)


def button(parent, text, command, primary=False):
    return tk.Button(parent, text=text, command=command, cursor="hand2", relief="flat", borderwidth=0,
                     bg=ACCENT if primary else LINE, fg=BG if primary else BRIGHT,
                     activebackground="#ffe1f1" if primary else "#394a6b",
                     activeforeground=BG if primary else BRIGHT, font=font(15, True), pady=10)


class Window:
    def __init__(self, root, publication, player, port=PORT):
        self.pub, self.player, self.root = publication, player, root
        self.process = None
        self.selection = None
        self.options = {}
        self.art = {}
        root.title("往世之弈  ·  内容发布台")
        root.configure(bg=BG)
        root.resizable(False, False)
        root.protocol("WM_DELETE_WINDOW", self.close)
        frame = tk.Frame(root, bg=BG, padx=26, pady=23)
        frame.pack()
        header = tk.Frame(frame, bg=BG)
        header.pack(fill="x", pady=(0, 17))
        label(header, "往世之弈", 23, BRIGHT, True).pack(side="left")
        label(header, "    /    内容发布台", 17, MUTED).pack(side="left", pady=(5, 0))
        self.connected = label(header, size=13, color=MINT)
        self.connected.pack(side="right")
        catalog, _, courtyard = locations()
        for name, file in [(STAR, catalog / "Starfall.png"), (RESET, courtyard)]:
            with Image.open(file) as image:
                self.art[name] = ImageTk.PhotoImage(image.resize((544, 306), Image.Resampling.LANCZOS), master=root)

        body = tk.Frame(frame, bg=BG)
        body.pack(fill="x")
        left = tk.Frame(body, bg=SURFACE)
        left.pack(side="left", fill="both")
        self.preview = tk.Label(left, bd=0, bg=BG)
        self.preview.pack()
        self.next_title = label(left, size=16, bold=True)
        self.next_title.pack(anchor="w", padx=16, pady=(12, 4))
        self.next_detail = label(left, size=13, color=MUTED)
        self.next_detail.pack(anchor="w", padx=16, pady=(0, 15))

        right = tk.Frame(body, bg=BG, width=278, height=382)
        right.pack(side="left", padx=(20, 0), fill="y")
        right.pack_propagate(False)
        label(right, "选择下一次发布", 16, BRIGHT, True).pack(anchor="w", pady=(0, 10))
        for key, name, detail in [
            (STAR, "星海棋局", "更换开局画面，初始崩坏能 8 点"),
            (REUSE, "只调补给", "沿用星海图片，初始崩坏能 6 点"),
            (RESET, "重返庭院", "恢复原始 3D 开场与 6 点崩坏能"),
        ]:
            row = tk.Frame(right, cursor="hand2", bg=SURFACE, highlightthickness=1,
                           highlightbackground=LINE, padx=14, pady=11)
            row.pack(fill="x", pady=(0, 9))
            title = label(row, name, 15, bold=True)
            title.pack(anchor="w")
            caption = label(row, detail, 13, MUTED)
            caption.pack(anchor="w", pady=(4, 0))
            for widget in (row, title, caption):
                widget.bind("<Button-1>", lambda event, mode=key: self.select(mode))
            self.options[key] = row, title, caption
        button(right, "发布所选内容", self.publish, True).pack(fill="x", pady=(3, 9))
        self.launch = button(right, "启动演示客户端", self.play)
        self.launch.pack(fill="x")
        if not player.is_file():
            self.launch.configure(state="disabled", text="等待外部客户端连接")

        status = tk.Frame(frame, bg=SURFACE, padx=16, pady=13)
        status.pack(fill="x", pady=(18, 11))
        self.active = label(status, size=14, bold=True)
        self.active.pack(side="left")
        self.traffic = label(status, size=13, color=MINT)
        self.traffic.pack(side="right")
        label(frame, "在游戏主菜单确认更新。对局中发布的内容会等到返回主菜单再提示。", 13, MUTED).pack(anchor="w")
        self.connection = label(frame, f"仅本机  127.0.0.1:{port}    ·    已签名清单    ·    流量按本次发布统计", 12, MUTED)
        self.connection.pack(anchor="w", pady=(5, 0))
        self.select(STAR)
        self.server = listen(self.pub, port)
        self.thread = threading.Thread(target=self.server.serve_forever, kwargs={"poll_interval": .1}, daemon=True)
        self.thread.start()
        self.refresh()

    def select(self, mode):
        self.selection = mode
        for key, (row, title, caption) in self.options.items():
            row.configure(highlightbackground=ACCENT if mode == key else LINE)
            title.configure(fg=ACCENT if mode == key else BRIGHT)
        self.preview.configure(image=self.art[RESET if mode == RESET else STAR])
        self.next_title.configure(text="预览    " + NAMES[mode])
        size = len(self.pub.catalog.png) / 1024**2
        self.next_detail.configure(text={
            STAR: f"星海主题图  ·  {size:.2f} MiB，校验命中本地缓存后无需再次下载",
            REUSE: "与星海棋局共用同一张图，可检查只改数值时的下载量",
            RESET: "直接使用游戏内的 3D 庭院，保留本地已校验的星海图片",
        }[mode])

    def publish(self):
        try:
            self.pub.publish(self.selection)
        except (ValueError, OSError) as error:
            messagebox.showerror("发布未完成", str(error), parent=self.root)

    def play(self):
        try:
            self.process = subprocess.Popen([str(self.player), "-EGTitlePreview", "-windowed",
                                             "-ResX=1280", "-ResY=720", "-NoSplash"], cwd=self.player.parent)
            self.launch.configure(state="disabled", text="客户端已启动")
        except OSError as error:
            messagebox.showerror("无法启动演示客户端", str(error), parent=self.root)

    def refresh(self):
        with self.pub.lock:
            item, traffic = self.pub.current, self.pub.traffic
            online = time.monotonic() - traffic.last_request < 10 and traffic.last_request > 0
            counts = f"清单 {traffic.manifests} 次     图片 {traffic.images} 次     {traffic.image_bytes:,} 字节"
        self.active.configure(text=f"已发布  r{item.revision}    {NAMES[item.mode]}" if item else "等待首次发布  ·  庭院 6 点")
        self.traffic.configure(text=counts)
        self.connected.configure(text="●  客户端已连接" if online else "●  等待客户端", fg=MINT if online else MUTED)
        if self.process and self.process.poll() is not None:
            self.process = None
            self.launch.configure(state="normal", text="启动演示客户端")
        self.timer = self.root.after(300, self.refresh)

    def close(self):
        self.root.after_cancel(self.timer)
        self.server.shutdown()
        self.server.server_close()
        self.thread.join()
        self.root.destroy()


def main():
    root = tk.Tk()
    root.withdraw()
    try:
        catalog = Catalog(*locations()[:2])
        folder = Path(sys.executable).parent if getattr(sys, "frozen", False) else Path(__file__).parent
        window = Window(root, Publication(catalog), folder / "Play/ElyGambit.exe")
    except OSError as error:
        detail = f"本机端口 {PORT} 已在使用。请检查是否已打开发布台。" if error.errno in (98, 10048, 10013) else str(error)
        messagebox.showerror("无法打开内容发布台", detail, parent=root)
        return
    except Exception as error:
        messagebox.showerror("演示包校验失败", str(error) or type(error).__name__, parent=root)
        return
    root.deiconify()
    root.mainloop()


if __name__ == "__main__":
    main()
