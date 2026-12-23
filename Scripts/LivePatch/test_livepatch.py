from __future__ import annotations

import json
import tempfile
import unittest
from pathlib import Path

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives.asymmetric import ec, ed25519

import livepatch as lp


class SignedSnapshot(unittest.TestCase):
    resources = lp.LEGACY

    @staticmethod
    def issuer():
        return ec.generate_private_key(ec.SECP256R1())

    def setUp(self):
        self.key = self.issuer()
        self.public = lp.public_key(self.key)

    def test_distributed_baseline(self):
        fields = lp.verify((self.resources / "base.json").read_bytes(), (self.resources / "manifest.pub").read_text().strip())
        self.assertEqual(fields, {"product": "ElyGambit", "version": "1.0", "revision": 0})

    def test_canonical_round_trip(self):
        for revision, gold in [(0, None), (1, 0), (4, 7), (0x7FFFFFFF, 99)]:
            signed = lp.sign(self.key, revision, gold)
            self.assertEqual(lp.verify(signed, self.public), lp.payload(revision, gold))

    def test_rejected_values(self):
        for revision, gold in [(-1, None), (0, 1), (False, None), (1, None), (1, -1), (1, 100),
                               (1, True), ("1", 1), (1.25, 3), (0x80000000, 1)]:
            with self.subTest(revision=revision, gold=gold), self.assertRaises(ValueError):
                lp.sign(self.key, revision, gold)

    def test_no_in_place_changes(self):
        original = lp.sign(self.key, 1, 9)
        replacement = json.loads(lp.sign(self.key, 2, 8))
        for fields in [["sha256"], ["payload"], ["signature"], ["sha256", "payload"]]:
            changed = json.loads(original)
            for name in fields:
                changed[name] = replacement[name]
            with self.subTest(fields=fields), self.assertRaises((ValueError, InvalidSignature)):
                lp.verify(lp.canonical(changed), self.public)
        with self.assertRaises(InvalidSignature):
            lp.verify(original, lp.public_key(self.issuer()))

    def test_exact_envelope(self):
        signed = lp.sign(self.key, 1, 8)
        for body in [b"", b"{", b"null", b"\x00", b"\xff", b'{"payload":"x",' + signed[1:],
                     b'{"extra":1,' + signed[1:], signed + b"\n", signed + bytes(lp.LIMIT)]:
            with self.assertRaises(ValueError):
                lp.verify(body, self.public)

    def test_key_exclusion_and_atomic_write(self):
        with self.assertRaises(ValueError):
            lp.key_path(lp.ROOT / "never.pem")
        with tempfile.TemporaryDirectory() as scratch:
            key = Path(scratch) / "publisher.pem"
            manifest = Path(scratch) / "manifest.json"
            lp.generate(key)
            with self.assertRaises(FileExistsError):
                lp.generate(key)
            for revision in (1, 3):
                lp.save(manifest, lp.sign(self.key, revision, 9))
                self.assertEqual(lp.verify(manifest.read_bytes(), self.public)["revision"], revision)
            self.assertEqual(set(Path(scratch).iterdir()), {key, manifest})


class Ed25519Snapshot(SignedSnapshot):
    resources = lp.RESOURCES

    @staticmethod
    def issuer():
        return ed25519.Ed25519PrivateKey.generate()

    def test_release_trust_anchor(self):
        signed = (lp.RESOURCES / "base.json").read_bytes()
        pinned = (lp.RESOURCES / "manifest.pub").read_bytes().decode("ascii")
        self.assertEqual(len(lp.decode(pinned)), 32)
        self.assertEqual(len(lp.decode(json.loads(signed)["signature"])), 64)
        self.assertEqual(json.loads(signed)["payload"], json.loads((lp.LEGACY / "base.json").read_bytes())["payload"])
        for wrong in [self.public, (lp.LEGACY / "manifest.pub").read_text()]:
            with self.assertRaises(InvalidSignature):
                lp.verify(signed, wrong)
        for wrong in [(lp.LEGACY / "base.json").read_bytes(), lp.sign(self.key, 0, None)]:
            with self.assertRaises(InvalidSignature):
                lp.verify(wrong, pinned)

    def test_new_issuer_and_canonical_key(self):
        with tempfile.TemporaryDirectory() as temp:
            saved = Path(temp) / "issuer.pem"
            generated = lp.generate(saved)
            self.assertEqual(len(lp.decode(generated)), 32)
            key = lp.serialization.load_pem_private_key(saved.read_bytes(), password=None)
            self.assertIsInstance(key, ed25519.Ed25519PrivateKey)
            envelope = lp.sign(key, 2, 7)
            self.assertEqual(lp.verify(envelope, generated)["gold"], 7)
            for invalid in ["", generated + "\n", generated[:-1], lp.b64(bytes(33))]:
                with self.assertRaises(ValueError):
                    lp.verify(envelope, invalid)


if __name__ == "__main__":
    unittest.main()
