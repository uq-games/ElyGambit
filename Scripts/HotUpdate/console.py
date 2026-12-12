"""Local operator console. This process serves only published data, never private keys."""
import json
from pathlib import Path
import sys
import threading
import tkinter as tk
from tkinter import messagebox

from publish import config, server


def run(root):
    app = tk.Tk()
    app.title('往世之弈  ·  本机发布台')
    app.resizable(False, False)
    bg = '#201f32'
    app.configure(bg=bg, padx=32, pady=24)
    try:
        httpd = server(root)
    except OSError as error:
        messagebox.showerror('无法启动本机服务', str(error))
        app.destroy()
        return
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    status = tk.StringVar()
    def label(text, color, size):
        tk.Label(app, text=text, font=('Microsoft YaHei UI', size, 'bold'), fg=color,
                 bg=bg, anchor='w').pack(fill='x', pady=4)
    label('ELYGAMBIT     /     LOCAL   RELEASE', '#efb7c8', 10)
    label('运行时配置发布', '#fff0dd', 18)
    label('服务运行中    •    127.0.0.1:18761', '#8cddcc', 10)
    def current():
        return json.loads((root/'web'/'config.json').read_bytes())
    def refresh():
        info = current()
        status.set("已发布  r%d     /     开局资源  %d" % (info['revision'], info['startingGold']))
    def send(amount):
        try:
            config(root, amount, current()['revision'] + 1)
            refresh()
        except Exception as error:
            messagebox.showerror('发布失败', str(error))
    def watch():
        # The CLI can publish to the same directory while this console is open.
        try:
            refresh()
        except (OSError, ValueError, KeyError, TypeError):
            status.set('配置暂不可用，等待有效配置')
        app.after(1000, watch)
    watch()
    tk.Label(app, textvariable=status, fg='#faf3ef', bg=bg,
             font=('Microsoft YaHei UI', 12)).pack(anchor='w', pady=18)
    tools = tk.Frame(app, bg=bg)
    tools.pack(fill='x')
    for value in (6, 8):
        tk.Button(tools, text='发布  %d  点' % value, font=('Microsoft YaHei UI', 11, 'bold'),
                  relief='flat', width=15, pady=6, bg='#f5bacb' if value==8 else '#e4e2ed',
                  command=lambda v=value: send(v)).pack(side='left',padx=3)
    label('客户端每 10 秒检查一次，下一局生效。', '#b9b7c9', 10)
    app.mainloop()
    httpd.shutdown()
    httpd.server_close()


if __name__ == '__main__':
    run(Path(sys.executable if getattr(sys,'frozen',False) else __file__).resolve().parent)
