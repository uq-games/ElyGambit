"""Offline publisher. Serve only immutable packs, signed index and local demo JSON."""
import argparse
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
import tempfile
import zipfile

import zstandard as zstd
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

from format_eg import (PORT, LAUNCHERS, atomic, encode, digest, pieces, require,
                       safe_path, verify)


def create_key(root):
    root.mkdir(parents=True, exist_ok=True)
    key = Ed25519PrivateKey.generate()
    with (root / 'signing.key').open('xb') as stream:
        stream.write(key.private_bytes_raw())
    atomic(root / 'public.bin', key.public_key().public_bytes_raw())


def extract(archive, dest):
    require(not dest.exists(), '请指定新的解压目录')
    with zipfile.ZipFile(archive) as z:
        for item in z.infolist():
            if item.is_dir():
                continue
            name = item.filename if item.flag_bits & 0x800 else item.filename.encode('cp437').decode('gbk')
            file = safe_path(dest, name)
            file.parent.mkdir(exist_ok=True, parents=True)
            with z.open(item) as src, file.open('xb') as out:
                for buf in iter(lambda: src.read(1 << 20), b''):
                    out.write(buf)


def release_files(root):
    metadata = json.loads((root / 'RELEASE-METADATA.json').read_text('utf-8-sig'))
    require((metadata['project'], metadata['platform'], metadata['configuration']) ==
            ('ElyGambit', 'Win64', 'Shipping'), '不是 ElyGambit Win64 Shipping')
    result = {}
    for line in (root / 'SHA256SUMS.txt').read_text('utf-8-sig').splitlines():
        expected, name = line.split('  ', 1)
        if name == LAUNCHERS[0] and not (root / name).exists():
            name = LAUNCHERS[1]
        file = safe_path(root, name)
        require(digest(file) == expected and name not in result, '原始发行包校验失败 ' + name)
        result[name] = file
    require('RELEASE-METADATA.json' in result, '缺少版本信息')
    result['SHA256SUMS.txt'] = root / 'SHA256SUMS.txt'
    return metadata['version'], result


def publish(root, release, serial, notice):
    version, files = release_files(release)
    key = Ed25519PrivateKey.from_private_bytes((root / 'signing.key').read_bytes())
    pub = (root / 'public.bin').read_bytes()
    web = root / 'web'
    web.mkdir(exist_ok=True)
    index = web / 'manifest.json'
    if index.exists():
        require(serial > verify(index.read_bytes(), pub)['serial'], '构建序号必须递增')
    blocks, entries = {}, {}
    compressor = zstd.ZstdCompressor(level=3)
    with tempfile.NamedTemporaryFile(dir=web, delete=False) as pack:
        for name, path in sorted(files.items()):
            h = hashlib.sha256()
            parts = []
            for k, _, raw in pieces(path):
                parts.append(k)
                h.update(raw)
                if k not in blocks:
                    frame = compressor.compress(raw)
                    blocks[k] = [pack.tell(), len(frame), len(raw)]
                    pack.write(frame)
            entries[name] = dict(sha=h.hexdigest(), size=path.stat().st_size, parts=parts)
    tmp = Path(pack.name)
    identity = digest(tmp)
    tmp.replace(web / (identity + '.pack'))
    doc = dict(format=1, product='ElyGambit-Win64-Shipping', version=version,
               serial=serial, pack=identity, notice=notice, files=entries, blocks=blocks)
    signed = encode(dict(manifest=doc, signature=key.sign(encode(doc)).hex()))
    verify(signed, pub)
    atomic(root / f'build-{serial}.json', signed)
    atomic(index, signed)
    print(version, serial, len(files), len(blocks), identity)


def config(root, gold, revision, client='1.0.0-rc2'):
    file = root / 'web' / 'config.json'
    require(type(gold) is int and 0 <= gold <= 99 and type(revision) is int
            and 0 < revision <= 2147483647, '配置数值越界')
    if file.exists():
        require(revision > json.loads(file.read_bytes())['revision'], '配置版本必须递增')
    atomic(file, encode(dict(schemaVersion=1, revision=revision, compatibleClient=client,
                             startingGold=gold)))


class Handler(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, fmt, *args):
        pass

    def do_GET(self):
        name = self.path[1:]
        if not (name in ('manifest.json', 'config.json') or re.fullmatch('[a-f0-9]{64}[.]pack', name)):
            return self.send_error(404)
        try:
            with safe_path(self.server.web, name).open('rb') as f:
                if name.endswith('.pack'):
                    match = re.fullmatch(r'bytes=(\d+)-(\d+)', self.headers.get('Range', ''))
                    if not match:
                        return self.send_error(416)
                    start, end = map(int, match.groups())
                    total = f.seek(0, 2)
                    if not (0 <= start <= end < total and end - start < 2 << 20):
                        return self.send_error(416)
                    f.seek(start)
                    payload = f.read(end - start + 1)
                    self.send_response(206)
                    self.send_header('Content-Range', f'bytes {start}-{end}/{total}')
                    self.send_header('Content-Type', 'application/octet-stream')
                else:
                    payload = f.read()
                    self.send_response(200)
                    self.send_header('Content-Type', 'application/json')
                self.send_header('Content-Length', str(len(payload)))
                self.send_header('Cache-Control', 'no-store')
                self.end_headers()
                self.wfile.write(payload)
        except FileNotFoundError:
            self.send_error(404)
        except (ConnectionResetError, BrokenPipeError, ConnectionAbortedError):
            self.close_connection = True


def server(root, port=PORT):
    httpd = ThreadingHTTPServer(('127.0.0.1', port), Handler)
    httpd.web = root / 'web'
    return httpd


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('root', type=Path)
    commands = p.add_subparsers(dest='action', required=True)
    commands.add_parser('init')
    commands.add_parser('serve')
    sub = commands.add_parser('extract')
    sub.add_argument('archive', type=Path)
    sub.add_argument('dest', type=Path)
    sub = commands.add_parser('publish')
    sub.add_argument('release', type=Path)
    sub.add_argument('serial', type=int)
    sub.add_argument('notice')
    sub = commands.add_parser('config')
    sub.add_argument('gold', type=int)
    sub.add_argument('revision', type=int)
    a = p.parse_args()
    if a.action == 'init':
        create_key(a.root)
    elif a.action == 'extract':
        extract(a.archive, a.dest)
    elif a.action == 'publish':
        publish(a.root, a.release, a.serial, a.notice)
    elif a.action == 'config':
        config(a.root, a.gold, a.revision)
    else:
        with server(a.root) as service:
            service.serve_forever()
