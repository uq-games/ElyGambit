"""Build and check a signed 1.0 rules snapshot. Only run the signing command on the publisher."""
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import os
import tempfile
from pathlib import Path

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, ed25519, utils

ROOT = Path(__file__).resolve().parents[2]
LEGACY = ROOT / "Plugins" / "EGLivePatch" / "Resources"
RESOURCES = LEGACY / "Ed25519"
SigningKey = ed25519.Ed25519PrivateKey | ec.EllipticCurvePrivateKey
LIMIT = 4096


def canonical(fields: dict) -> bytes:
    return json.dumps(fields, sort_keys=True, separators=(",", ":"), allow_nan=False).encode("ascii")


def b64(raw: bytes) -> str:
    return base64.b64encode(raw).decode("ascii")


def decode(text: str, size: int | None = None) -> bytes:
    if not isinstance(text, str):
        raise ValueError("expected a base64 string")
    raw = base64.b64decode(text, validate=True)
    if b64(raw) != text or (size is not None and len(raw) != size):
        raise ValueError("wrong length or non-canonical encoding")
    return raw


def payload(revision: int, gold: int | None) -> dict:
    if type(revision) is not int or not 0 <= revision <= 0x7FFFFFFF:
        raise ValueError("revision must be a non-negative int32")
    fields = {"product": "ElyGambit", "revision": revision, "version": "1.0"}
    if revision == 0:
        if gold is not None:
            raise ValueError("the embedded baseline uses the campaign's authored economy")
    elif type(gold) is int and 0 <= gold <= 99:
        fields["gold"] = gold
    else:
        raise ValueError("a positive revision requires gold in 0..99")
    return fields


def public_key(key: SigningKey) -> str:
    if isinstance(key, ed25519.Ed25519PrivateKey):
        return b64(key.public_key().public_bytes_raw())
    # Retain the pre-RC public fixtures for offline interoperability tests.
    if not isinstance(key, ec.EllipticCurvePrivateKey) or not isinstance(key.curve, ec.SECP256R1):
        raise ValueError("unsupported signing key")
    point = key.public_key().public_numbers()
    return b64(point.x.to_bytes(32, "big") + point.y.to_bytes(32, "big"))


def sign(key: SigningKey, revision: int, gold: int | None) -> bytes:
    plain = canonical(payload(revision, gold))
    if isinstance(key, ed25519.Ed25519PrivateKey):
        signature = key.sign(plain)
    else:
        if not isinstance(key, ec.EllipticCurvePrivateKey) or not isinstance(key.curve, ec.SECP256R1):
            raise ValueError("unsupported signing key")
        r, s = utils.decode_dss_signature(key.sign(plain, ec.ECDSA(hashes.SHA256())))
        signature = r.to_bytes(32, "big") + s.to_bytes(32, "big")
    envelope = canonical({"payload": b64(plain), "sha256": hashlib.sha256(plain).hexdigest(), "signature": b64(signature)})
    verify(envelope, public_key(key))
    return envelope


def verify(envelope: bytes, pinned_key: str) -> dict:
    if not 0 < len(envelope) <= LIMIT:
        raise ValueError("invalid manifest length")
    record = json.loads(envelope.decode("ascii"))
    if not isinstance(record, dict) or set(record) != {"payload", "sha256", "signature"} or canonical(record) != envelope:
        raise ValueError("invalid envelope")
    plain = decode(record["payload"])
    if hashlib.sha256(plain).hexdigest() != record["sha256"]:
        raise ValueError("wrong SHA-256")
    signature = decode(record["signature"], 64)
    # The caller supplies the trust anchor. The envelope cannot select a verifier.
    raw = decode(pinned_key)
    if len(raw) == 32:
        ed25519.Ed25519PublicKey.from_public_bytes(raw).verify(signature, plain)
    elif len(raw) == 64:
        key = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), b"\x04" + raw)
        der = utils.encode_dss_signature(int.from_bytes(signature[:32], "big"), int.from_bytes(signature[32:], "big"))
        key.verify(der, plain, ec.ECDSA(hashes.SHA256()))
    else:
        raise ValueError("unsupported verification key")
    fields = json.loads(plain.decode("ascii"))
    if not isinstance(fields, dict) or canonical(payload(fields.get("revision"), fields.get("gold"))) != plain:
        raise ValueError("invalid product, version or fields")
    return fields


def key_path(path: Path) -> Path:
    path = path.expanduser().resolve()
    if path.is_relative_to(ROOT):
        raise ValueError("store the signing key outside the project")
    return path


def generate(path: Path) -> str:
    path = key_path(path)
    key = ed25519.Ed25519PrivateKey.generate()
    with os.fdopen(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as f:
        f.write(key.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    return public_key(key)


def save(path: Path, body: bytes) -> None:
    path.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as output:
        output.write(body)
        scratch = Path(output.name)
    try:
        os.replace(scratch, path)
    finally:
        scratch.unlink(missing_ok=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    cmds = parser.add_subparsers(dest="task", required=True)
    new = cmds.add_parser("keygen", help="create an offline, publisher-only signing key")
    new.add_argument("--private", type=Path, required=True)
    build = cmds.add_parser("build", help="write one standalone manifest")
    build.add_argument("--private", type=Path, required=True)
    build.add_argument("--revision", type=int, required=True)
    build.add_argument("--gold", type=int)
    build.add_argument("--output", type=Path, required=True)
    build.add_argument("--public", type=Path, help="write the verification key when building revision zero")
    check = cmds.add_parser("verify")
    check.add_argument("--public", type=Path, default=RESOURCES / "manifest.pub")
    check.add_argument("--manifest", type=Path, default=RESOURCES / "base.json")
    args = parser.parse_args()
    try:
        if args.task == "keygen":
            print(generate(args.private))
        elif args.task == "build":
            path = key_path(args.private)
            if path == args.output.resolve() or (args.public and (args.revision or
                    args.public.resolve() in {path, args.output.resolve()})):
                raise ValueError("the signing key, verification key and baseline must be separate files")
            key = serialization.load_pem_private_key(path.read_bytes(), password=None)
            if not isinstance(key, ed25519.Ed25519PrivateKey):
                raise ValueError("release manifests require an Ed25519 signing key")
            body = sign(key, args.revision, args.gold)
            if args.public:
                save(args.public, public_key(key).encode("ascii"))
            save(args.output, body)
            print(f"1.0 r{args.revision} ({len(body)} bytes)")
        else:
            pinned = args.public.read_bytes().decode("ascii")
            decode(pinned, 32)
            with args.manifest.open("rb") as source:
                fields = verify(source.read(LIMIT + 1), pinned)
            print(canonical(fields).decode("ascii"))
    except (ValueError, OSError, InvalidSignature, RecursionError) as exc:
        parser.error(str(exc) or "invalid signature")


if __name__ == "__main__":
    main()
