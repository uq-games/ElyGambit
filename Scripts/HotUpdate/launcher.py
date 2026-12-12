"""ElyGambit desktop client. The packaged public key is the only release trust anchor."""
import argparse
import queue
import random
import sys
import threading
import time
import tkinter as tk
from pathlib import Path

from cryptography.exceptions import InvalidSignature
from updater import Client

INK, PAPER, ROSE, MUTED = '#171827', '#fff0dd', '#f5bacb', '#b9b7c9'
MINT = '#8cddcc'


class Launcher:
    def __init__(self, root, client, game_args):
        self.root, self.client, self.game_args = root, client, game_args
        self.busy = False
        self.events = queue.Queue()
        self.client.progress = lambda *args: self.events.put(('progress', args))
        root.title('ElyGambit  ·  往世之弈    |    启动器')
        root.resizable(False, False)
        root.protocol('WM_DELETE_WINDOW', self.close)
        self.view = c = tk.Canvas(root, width=800, height=480, bg=INK, highlightthickness=0)
        c.pack()
        c.create_rectangle(0, 0, 800, 207, fill='#262139', width=0)
        rng = random.Random(27)
        for i in range(150):
            x, y = rng.randrange(360, 799), rng.randrange(7, 207)
            c.create_oval(x, y, x+1, y+1, outline=rng.choice(['#ad8799','#65536d','#4a4058']))
        for i in range(4):
            d = 46 + 23*i
            c.create_oval(646-d, 101-d, 646+d, 101+d, outline='#71576e')
        for x, y, d in [(646,101,82),(552,69,13),(747,131,17),(563,169,6)]:
            c.create_polygon(x,y-d,x+d*.16,y-d*.19,x+d*.65,y,x+d*.16,y+d*.19,
                             x,y+d,x-d*.16,y+d*.19,x-d*.65,y,x-d*.16,y-d*.19,
                             outline=PAPER, fill='#543950')
        c.create_line(0,207,800,207,fill='#76586a')
        self.label(43, 37, 'E L Y G A M B I T     /     W I N 6 4', 10, ROSE, True)
        self.label(40, 99, '往 世 之 弈', 34, PAPER, True)
        self.local = self.label(43, 166, '正在读取游戏版本…', 11, MUTED)
        self.remote = self.label(43, 246, '正在连接本机发布服务', 13, MINT, True)
        self.note = self.label(43, 282, '', 10, MUTED)
        self.status = self.label(43, 328, '', 10, PAPER)
        c.create_rectangle(43,353,757,359,fill='#393649',width=0)
        self.bar = c.create_rectangle(43,353,43,359,fill=MINT,width=0)
        self.buttons = []
        for x, width, text, task in [(43,93,'检查版本','check'),(146,93,'版本回滚','rollback'),
                                     (249,86,'暂停','pause'),(415,145,'更新 / 修复','update'),
                                     (570,187,'启动游戏    ›','play')]:
            main = task == 'play'
            b = tk.Button(root, text=text, relief='flat', borderwidth=0, cursor='hand2',
                          font=('Microsoft YaHei UI', 11 if main else 10, 'bold'),
                          bg=ROSE if main else '#343246', fg=INK if main else PAPER,
                          activebackground=PAPER, activeforeground=INK, disabledforeground='#77748a',
                          command=lambda action=task: self.start(action))
            b.place(x=x, y=394, width=width, height=49)
            self.buttons.append((b, task))
        root.after(100, self.pump)
        self.start('check')

    def label(self, x, y, text, size, color, bold=False):
        return self.view.create_text(x, y, anchor='w', fill=color, text=text,
                 font=('Microsoft YaHei UI', size, 'bold' if bold else 'normal'))

    def message(self, label, text):
        self.view.itemconfigure(label, text=str(text).replace('\n', ' ')[:65])

    def close(self):
        if self.busy:
            self.client.cancel.set()
            self.message(self.status, '正在安全停止，请稍后关闭')
        else:
            self.root.destroy()

    def controls(self, busy):
        self.busy = busy
        for button, task in self.buttons:
            enabled = (task == 'pause') if busy else (task != 'pause')
            button.config(state='normal' if enabled else 'disabled')

    def start(self, task):
        if task == 'pause':
            self.client.cancel.set()
            return
        if self.busy:
            return
        self.controls(True)
        self.clock = None
        self.view.coords(self.bar,43,353,43,359)
        self.message(self.status, '正在核对版本与文件…')
        threading.Thread(target=self.worker, args=(task,), daemon=True).start()

    def worker(self, task):
        try:
            def local():
                _, doc = self.client.installed()
                self.events.put(('local', f"当前版本    {doc['version']}    /    构建 {doc['serial']:03}" if doc else '尚未安装'))
                return doc
            old = local()
            if task == 'check':
                doc, _ = self.client.check()
                self.events.put(('remote', (doc['version'], doc['serial'], doc['notice'])))
                result = '已是最新版本' if doc == old else '发现新版本，点击「更新 / 修复」开始下载'
            elif task == 'update':
                stats = self.client.update()
                result = '校验通过    ·    本次接收 %.2f MB    ·    已复用缓存 %.2f MB' % (
                    (stats['manifest']+stats['payload'])/1e6, stats['resumed']/1e6)
            elif task == 'rollback':
                self.client.rollback()
                result = '版本切换成功，可启动游戏'
            else:
                self.client.play(self.game_args)
                result = '游戏已启动    ·    退出游戏后可更新或回滚'
            local()
            self.events.put(('done', result))
        except Exception as exc:
            msg = '清单签名无效' if isinstance(exc, InvalidSignature) else str(exc)
            if isinstance(exc, ConnectionError):
                msg = '发布服务未连接，可启动已安装版本'
            self.events.put(('error', msg))

    def pump(self):
        while not self.events.empty():
            action, value = self.events.get_nowait()
            if action == 'local':
                self.message(self.local, value)
            elif action == 'remote':
                self.message(self.remote, f'发布版本    {value[0]}    ·    构建 {value[1]:03}')
                self.message(self.note, value[2])
            elif action == 'progress':
                name, done, total = value
                ratio = done / max(total, 1)
                self.view.coords(self.bar,43,353,43+714*ratio,359)
                line = f'{name}     {ratio:.1%}'
                if name == '下载补丁':
                    if not self.clock:
                        self.clock = (time.monotonic(), done)
                    rate = (done-self.clock[1]) / max(time.monotonic()-self.clock[0], .05)
                    line += f'       {rate/1e6:.1f} MB/s      剩余 {(total-done)/1e6:.1f} / {total/1e6:.1f} MB'
                self.message(self.status, line)
            else:
                if action == 'error' and '发布服务' in value:
                    self.message(self.remote, '离线模式')
                self.message(self.status, value)
                self.controls(False)
        self.root.after(90, self.pump)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--windowed', action='store_true')
    parser.add_argument('--install', type=Path)
    args = parser.parse_args()
    base = Path(sys.executable if getattr(sys,'frozen',False) else __file__).resolve().parent
    key = Path(__file__).with_name('public.bin').read_bytes()
    app = tk.Tk()
    Launcher(app, Client(args.install or base / 'Install', key),
             ['-windowed','-ResX=1280','-ResY=720'] if args.windowed else [])
    app.mainloop()
