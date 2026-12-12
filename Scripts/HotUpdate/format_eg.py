"""On-disk update format shared by the offline publisher and Win64 launcher."""
import hashlib
import json
import mmap
import os
from pathlib import Path, PureWindowsPath
import re
import tempfile

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey

PORT = 18761
MAX_BLOCK = 262144
MAX_MANIFEST = 16 << 20
HEX = re.compile('[0-9a-f]{64}')
LAUNCHERS = ('ElyGambit.exe', '启动游戏.exe')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def encode(obj):
    return json.dumps(obj, sort_keys=True, ensure_ascii=False, separators=(',', ':')).encode()


def sha(data):
    return hashlib.sha256(data).hexdigest()


def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as stream:
        for buf in iter(lambda: stream.read(1 << 20), b''):
            h.update(buf)
    return h.hexdigest()


def atomic(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        temp = Path(f.name)
        try:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        except BaseException:
            f.close()
            temp.unlink(missing_ok=True)
            raise
    try:
        os.replace(temp, path)
    finally:
        temp.unlink(missing_ok=True)


def safe_path(root, name):
    require(isinstance(name, str) and 0 < len(name) < 512, '路径长度无效')
    current = root
    for part in name.split('/'):
        require(part and part[-1] not in ' .' and not re.search(r'[\\:<>"|?*\x00-\x1f]', part)
                and not PureWindowsPath(part).is_reserved(), '无效路径 ' + name)
        current = current / part
        if os.path.lexists(current):
            require(not getattr(current.lstat(), 'st_file_attributes', 0) & 1024
                    and not current.is_symlink(), '不允许链接 ' + name)
    require(current.resolve().is_relative_to(root.resolve()), '路径越界')
    return current


def pieces(path, fixed=0):
    """Yield (digest, offset, raw block). Bound scan after shifted content."""
    if path.stat().st_size == 0:
        return
    with path.open('rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as view:
        pos = 0
        while pos < len(view):
            end = min(len(view), pos + (fixed or MAX_BLOCK))
            if not fixed:
                cut = view.find(b'\x35\xa7', pos + 16384, end)
                if cut >= 0:
                    end = cut + 2
            raw = view[pos:end]
            yield sha(raw), pos, raw
            pos = end


def verify(envelope, public):
    require(len(envelope) <= MAX_MANIFEST, '清单过大')
    obj = json.loads(envelope)
    doc = obj['manifest']
    Ed25519PublicKey.from_public_bytes(public).verify(bytes.fromhex(obj['signature']), encode(doc))
    require(doc['format'] == 1 and doc['product'] == 'ElyGambit-Win64-Shipping'
            and HEX.fullmatch(doc['pack']) and re.fullmatch(r'[\w.-]{1,60}', doc['version'])
            and type(doc['serial']) is int and doc['serial'] > 0, '清单不兼容')
    offset = 0
    sizes = {}
    for key, (start, length, size) in sorted(doc['blocks'].items(), key=lambda item: item[1][0]):
        require(HEX.fullmatch(key) and start == offset and 0 < length <= MAX_BLOCK + 4096
                and 0 < size <= MAX_BLOCK, '分块信息无效')
        offset += length
        sizes[key] = size
    names = set()
    for name, info in doc['files'].items():
        require(name.casefold() not in names and HEX.fullmatch(info['sha'])
                and sum(sizes[k] for k in info['parts']) == info['size'], '文件信息无效')
        names.add(name.casefold())
    require(sum(n in doc['files'] for n in LAUNCHERS) == 1, '缺少唯一启动入口')
    return doc
