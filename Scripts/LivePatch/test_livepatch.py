from __future__ import annotations

import json
import tempfile
import threading
import unittest
from http.client import HTTPConnection
from pathlib import Path

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives.asymmetric import ec, ed25519

import livepatch as lp
from preview_server import Catalog, Publication, listen, locations, STAR, REUSE, RESET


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


class TitleRelease(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.folder, cls.pins, _ = locations()
        cls.catalog = Catalog(cls.folder, cls.pins)
        cls.key = (cls.pins / "manifest.pub").read_text("ascii")

    def test_signed_artwork_and_separate_issuer(self):
        offer = self.catalog.offers[1]
        message = lp.verify(offer.body, self.key)
        self.assertEqual(message, lp.payload(1, 8, lp.artwork(self.catalog.png)))
        with self.assertRaises(InvalidSignature):
            lp.verify(offer.body, (lp.RESOURCES / "manifest.pub").read_text("ascii"))
        with self.assertRaises(InvalidSignature):
            lp.verify((lp.RESOURCES / "base.json").read_bytes(), self.key)

    def test_limits_and_content_contract(self):
        png = self.catalog.png
        digest, size = lp.artwork(png)
        self.assertEqual(size, len(png))
        for invalid in [b"", png[:32], png[:-1], png[:16] + b"\xff" * 4 + png[20:], png + bytes(lp.IMAGE_LIMIT)]:
            with self.assertRaises(ValueError):
                lp.artwork(invalid)
        for bad in [("..", size), (digest.upper(), size), (digest, True), (digest, lp.IMAGE_LIMIT + 1)]:
            with self.assertRaises(ValueError):
                lp.payload(3, 8, bad)
        with self.assertRaises(ValueError):
            lp.payload(0, None, (digest, size))
        key = ed25519.Ed25519PrivateKey.generate()
        self.assertEqual(lp.verify(lp.sign(key, 5, 8, png), lp.public_key(key)), lp.payload(5, 8, (digest, size)))

    def test_publisher_round_trip(self):
        with tempfile.TemporaryDirectory() as scratch:
            path = Path(scratch) / "active"
            publication = Publication(self.catalog, path)
            with listen(publication, 0) as server:
                thread = threading.Thread(target=server.serve_forever, args=(.05,), daemon=True)
                thread.start()
                def fetch(endpoint):
                    client = HTTPConnection(*server.server_address, timeout=5)
                    try:
                        client.request("GET", endpoint)
                        result = client.getresponse()
                        return result.status, result.read()
                    finally:
                        client.close()
                try:
                    self.assertEqual(fetch("/manifest.json"), (204, b""))
                    self.assertEqual(fetch("/images/../offers.jsonl")[0], 404)
                    cache = {}
                    for index, mode in enumerate([STAR, REUSE, RESET, STAR], 1):
                        offer = publication.publish(mode)
                        status, body = fetch("/manifest.json")
                        self.assertEqual((status, body), (200, offer.body))
                        doc = lp.verify(body, self.key)
                        self.assertEqual(doc["revision"], index)
                        self.assertEqual(doc["gold"], 8 if mode == STAR else 6)
                        if mode == RESET:
                            self.assertNotIn("art", doc)
                            self.assertEqual(fetch(self.catalog.image_path)[0], 404)
                        elif doc["art"] not in cache:
                            status, png = fetch(self.catalog.image_path)
                            self.assertEqual(status, 200)
                            self.assertEqual(lp.artwork(png), (doc["art"], doc["bytes"]))
                            cache[doc["art"]] = png
                        self.assertEqual(Publication(self.catalog, path).current, offer)
                    self.assertEqual(len(cache), 1)
                finally:
                    server.shutdown()
                    thread.join()


if __name__ == "__main__":
    unittest.main()
