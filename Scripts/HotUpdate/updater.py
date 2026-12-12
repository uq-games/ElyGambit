"""Signed, side-by-side Windows installs. Only state.json selects a playable build."""
from concurrent.futures import ThreadPoolExecutor, as_completed
from contextlib import closing, contextmanager, ExitStack
import http.client
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import threading
import time
import uuid

import psutil
import zstandard as zstd

from format_eg import (PORT, MAX_MANIFEST, MAX_BLOCK, LAUNCHERS, atomic, digest, encode,
                       pieces, require, safe_path, sha, verify)


@contextmanager
def exclusive(root):
    import msvcrt
    root.mkdir(parents=True, exist_ok=True)
    with (root / 'update.lock').open('a+b') as f:
        f.seek(0)
        msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
        try:
            yield
        finally:
            f.seek(0)
            msvcrt.locking(f.fileno(), msvcrt.LK_UNLCK, 1)


def validate(folder, doc):
    for name, file in doc['files'].items():
        path = safe_path(folder, name)
        require(path.is_file() and path.stat().st_size == file['size'] and
                digest(path) == file['sha'], '文件校验失败，请修复 ' + name)


def ranges(doc, needed):
    group = []
    for key in sorted(needed, key=lambda k: doc['blocks'][k][0]):
        offset, length, _ = doc['blocks'][key]
        if group and (offset != end or offset + length - begin > 1 << 20):
            yield begin, end, group
            group = []
        if not group:
            begin = offset
        end = offset + length
        group.append(key)
    if group:
        yield begin, end, group


def unpack(frame, expected, size):
    require(zstd.frame_content_size(frame) == size <= MAX_BLOCK, '压缩块长度错误')
    data = zstd.ZstdDecompressor(max_window_size=1024).decompress(frame, max_output_size=size)
    require(len(data) == size and sha(data) == expected, '分块校验失败')
    return data


def launch_game(command, folder):
    # Win32 children inherit the DLL search directory. A Shipping process must
    # not load the launcher's temporary VCRUNTIME140.dll and keep it locked.
    if os.name != 'nt' or not getattr(sys, 'frozen', False):
        return subprocess.Popen(command, cwd=folder)
    import ctypes
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    set_dir = kernel.SetDllDirectoryW
    set_dir.argtypes = [ctypes.c_wchar_p]
    set_dir.restype = ctypes.c_int
    if not set_dir(None):
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        return subprocess.Popen(command, cwd=folder)
    finally:
        if not set_dir(sys._MEIPASS):
            raise ctypes.WinError(ctypes.get_last_error())


class Client:
    def __init__(self, root, public, progress=lambda *args: None, port=PORT):
        self.root = Path(root).resolve()
        self.public = public
        self.progress = progress
        self.port = port
        self.statefile = self.root / 'state.json'
        self.cancel = threading.Event()
        self.stats = {}

    def state(self):
        return json.loads(self.statefile.read_bytes()) if self.statefile.exists() else {}

    def installed(self, slot='active'):
        token = self.state().get(slot)
        if not token:
            return None, None
        require(len(token) == 32 and all(c in '0123456789abcdef' for c in token), '版本指针无效')
        location = safe_path(self.root, 'versions/' + token)
        doc = verify((location / 'signed.json').read_bytes(), self.public)
        return safe_path(location, 'game'), doc

    def idle(self):
        for process in psutil.process_iter(['name', 'exe']):
            path = process.info['exe']
            if path and Path(path).is_relative_to(self.root) and (
                    process.info['name'] or '').lower() in (
                        'elygambit-win64-shipping.exe', 'elygambit.exe', '启动游戏.exe'):
                raise RuntimeError('请先退出游戏，当前版本未切换')

    def check(self):
        with closing(http.client.HTTPConnection('127.0.0.1', self.port, timeout=5)) as conn:
            conn.request('GET', '/manifest.json')
            response = conn.getresponse()
            require(response.status == 200, '版本服务不可用')
            envelope = response.read(MAX_MANIFEST + 1)
        doc = verify(envelope, self.public)
        self.check_version(doc, envelope)
        return doc, envelope

    def check_version(self, doc, envelope):
        state = self.state()
        serial = state.get('highest', 0)
        require(doc['serial'] > serial or
                (doc['serial'] == serial and state['identity'] == sha(envelope)), '拒绝旧版或重复构建序号')

    @contextmanager
    def stage(self):
        # On Windows a scanner can hold newly written EXEs open, blocking a directory
        # rename. Give each candidate its final UUID; only state.json makes it live.
        target = safe_path(self.root, 'versions/' + uuid.uuid4().hex)
        target.mkdir(parents=True)
        try:
            yield target
        finally:
            if target.name != self.state().get('active'):
                shutil.rmtree(target, ignore_errors=True)

    def commit(self, folder, envelope, doc, repair=False):
        validate(folder / 'game', doc)
        atomic(folder / 'signed.json', envelope)
        self.idle()
        state = self.state()
        token = folder.name
        if not repair:
            state['previous'] = state.get('active')
        state.update(active=token, highest=doc['serial'], identity=sha(envelope))
        atomic(self.statefile, encode(state))

    def bootstrap(self, source, envelope):
        with exclusive(self.root):
            require(not self.state(), '已初始化')
            doc = verify(envelope, self.public)
            with self.stage() as stage:
                for name in doc['files']:
                    file = safe_path(Path(stage) / 'game', name)
                    file.parent.mkdir(exist_ok=True, parents=True)
                    shutil.copyfile(safe_path(source, name), file)
                self.commit(Path(stage), envelope, doc)

    def rollback(self):
        with exclusive(self.root):
            self.idle()
            state = self.state()
            folder, doc = self.installed('previous')
            require(doc is not None, '没有可回滚的版本')
            validate(folder, doc)
            self.idle()
            state['active'], state['previous'] = state['previous'], state['active']
            atomic(self.statefile, encode(state))

    def play(self, args=()):
        with exclusive(self.root):
            self.idle()
            folder, doc = self.installed()
            require(doc is not None, '请先安装游戏')
            validate(folder, doc)
            exe = next(name for name in LAUNCHERS if name in doc['files'])
            return launch_game([str(folder / exe), '-EGHotUpdate', *args], folder)

    def guard(self):
        if self.cancel.is_set():
            raise InterruptedError('已暂停，下次将复用通过校验的块')

    def _transfer(self, doc, needed):
        """Resume by checking frames at their signed offsets, even after a hard exit."""
        path = safe_path(self.root, 'cache/' + doc['pack'] + '.part')
        path.parent.mkdir(exist_ok=True)
        have = set()
        if path.exists():
            with path.open('rb') as f:
                for key in needed:
                    self.guard()
                    start, length, size = doc['blocks'][key]
                    f.seek(start)
                    try:
                        unpack(f.read(length), key, size)
                        have.add(key)
                    except (ValueError, zstd.ZstdError):
                        pass
        total = sum(doc['blocks'][k][1] for k in needed)
        resumed = sum(doc['blocks'][k][1] for k in have)
        self.stats.update(resumed=resumed, payload=0, compressed=total, requests=0)
        self.progress('下载补丁', resumed, total)
        local = threading.local()
        connections = []
        lock = threading.Lock()

        def fetch(item):
            start, end, keys = item
            for attempt in range(3):
                self.guard()
                if not hasattr(local, 'conn'):
                    local.conn = http.client.HTTPConnection('127.0.0.1', self.port, timeout=10)
                    connections.append(local.conn)
                try:
                    local.conn.request('GET', '/' + doc['pack'] + '.pack',
                                       headers={'Range': f'bytes={start}-{end-1}'})
                    resp = local.conn.getresponse()
                    require(resp.status == 206 and resp.getheader('Content-Range', '').startswith(
                        f'bytes {start}-{end-1}/'), '服务未返回指定数据块')
                    raw = resp.read(end - start + 1)
                    with lock:
                        self.stats['payload'] += len(raw)
                        self.stats['requests'] += 1
                    require(len(raw) == end - start, '响应长度错误')
                    for key in keys:
                        pos, length, size = doc['blocks'][key]
                        unpack(raw[pos-start:pos-start+length], key, size)
                    return start, raw
                except (OSError, http.client.HTTPException, ValueError, zstd.ZstdError):
                    local.conn.close()
                    if attempt == 2:
                        raise
                    time.sleep(.2 * 2**attempt)

        done = resumed
        try:
            with path.open('r+b' if path.exists() else 'w+b') as cache, ThreadPoolExecutor(4) as pool:
                jobs = [pool.submit(fetch, item) for item in ranges(doc, needed - have)]
                try:
                    for job in as_completed(jobs):
                        self.guard()
                        start, raw = job.result()
                        cache.seek(start)
                        cache.write(raw)
                        done += len(raw)
                        self.progress('下载补丁', done, total)
                finally:
                    for job in jobs:
                        job.cancel()
        finally:
            for conn in connections:
                conn.close()
        return path

    def update(self):
        self.cancel.clear()
        with exclusive(self.root):
            self.idle()
            doc, envelope = self.check()
            source, old = self.installed()
            repair = old == doc
            self.stats = dict(manifest=len(envelope), payload=0, raw=0, requests=0, resumed=0)
            total = sum(file['size'] for file in doc['files'].values())
            self.stats['installed'] = total
            for name in doc['files']:
                safe_path(self.root, name)
            locations = {}
            if old:
                for i, name in enumerate(old['files']):
                    self.guard()
                    path = safe_path(source, name)
                    if path.is_file():
                        for key, pos, raw in pieces(path):
                            if key in doc['blocks']:
                                locations[key] = path, pos
                    self.progress('扫描本地资源', i+1, len(old['files']))
            needed = doc['blocks'].keys() - locations.keys()
            self.stats['raw'] = sum(doc['blocks'][k][2] for k in needed)
            if repair and not needed:
                try:
                    validate(source, doc)
                    self.progress('已是最新版本', 1, 1)
                    return self.stats
                except ValueError:
                    pass
            require(shutil.disk_usage(self.root).free > total + sum(b[1] for b in doc['blocks'].values()),
                    '磁盘空间不足，请预留完整副本和下载缓存所需空间')
            cache = self._transfer(doc, needed)
            with self.stage() as stage:
                done = 0
                with cache.open('rb') as pack, ExitStack() as handles:
                    sources = {}
                    for name, file in doc['files'].items():
                        target = safe_path(Path(stage) / 'game', name)
                        target.parent.mkdir(exist_ok=True, parents=True)
                        with target.open('xb') as out:
                            for k in file['parts']:
                                self.guard()
                                start, length, size = doc['blocks'][k]
                                if k in locations:
                                    path, pos = locations[k]
                                    if path not in sources:
                                        sources[path] = handles.enter_context(path.open('rb'))
                                    f = sources[path]
                                    f.seek(pos)
                                    raw = f.read(size)
                                else:
                                    pack.seek(start)
                                    raw = unpack(pack.read(length), k, size)
                                out.write(raw)
                                done += size
                        self.progress('重建文件', done, total)
                self.guard()
                self.progress('验证完整性', 0, 1)
                self.commit(Path(stage), envelope, doc, repair)
            cache.unlink(missing_ok=True)
            self.progress('更新完成', 1, 1)
            return self.stats
