"""Wire format shared by publisher and installer. Never executable content."""
import json
from pathlib import Path
import sys
import zlib

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
if not getattr(sys, "frozen", False):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from format_eg import HEX, encode, require, sha

PORT = 18763
CHANNEL = "ElyGambit-content-1"
PNG = bytes.fromhex("89504e470d0a1a0a0000000d494844520000078000000438")
LIMIT = 4 * 1024 * 1024 + 1025


def pack(spec, art):
    layout = dict(spec, row=0, revision=spec.get("revision", 1))
    raw = json.dumps(layout, ensure_ascii=True, sort_keys=True, separators=(",", ":"), allow_nan=False)
    return raw.encode("ascii") + b"\n" + art


def unpack(blob, number):
    header, art = blob.split(b"\n", 1)
    require(len(header) <= 1024 and header.isascii(), "配置头错误")
    spec = json.loads(header)
    require(number == spec["id"] and 1 <= number <= 999, "版本不匹配")
    if number == 1:
        require(art == b"native" and "gold" not in spec and "cards" not in spec, "基础包不能覆盖开局")
    else:
        require(art.startswith(PNG) and 32 <= len(art) <= LIMIT-1025, "标题图错误")
        require(spec["portrait"] in ("ally", "enemy"), "无效开场")
    crc = f"{zlib.crc32(art, zlib.crc32(header)):08x}"
    return header.decode("ascii"), art, crc


def read_pack(folder: Path, number):
    spec = json.loads((folder / f"{number}.json").read_bytes())
    art = b"native" if number == 1 else (folder / f"{number}.png").read_bytes()
    blob = pack(spec, art)
    unpack(blob, number)
    return blob


def describe(blob, number):
    return dict(product=CHANNEL, version=number, sha256=sha(blob), size=len(blob))


def verify_manifest(raw, key):
    require(len(raw) <= 2048, "清单过大")
    obj = json.loads(raw)
    data = obj["release"]
    Ed25519PublicKey.from_public_bytes(key).verify(bytes.fromhex(obj["signature"]), encode(data))
    require(data["product"] == CHANNEL and type(data["version"]) is int and 1 <= data["version"] <= 999
            and type(data["size"]) is int and 0 < data["size"] <= LIMIT
            and HEX.fullmatch(data["sha256"]), "发行清单不兼容")
    return data
