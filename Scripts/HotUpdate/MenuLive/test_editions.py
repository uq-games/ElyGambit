import http.client
from pathlib import Path
import shutil
import tempfile
import threading
import time
import unittest

from editions import Installer
from distribution import read_pack
from release_server import ContentServer, export_public, initialize, publish


class TestDelivery(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        shutil.copytree(Path(__file__).parent / "editions", self.root / "editions")
        initialize(self.root)
        publish(self.root, 1)
        self.server = ContentServer(self.root, port=0)
        self.server.daemon_threads = False  # Join paused transfers before removing the test directory.
        self.addCleanup(self.server.server_close)
        threading.Thread(target=self.server.serve_forever, args=(.01,), daemon=True).start()
        self.addCleanup(self.server.shutdown)
        self.app = self.restart()

    def restart(self):
        return Installer(self.root / "cache", (self.root / "public.bin").read_bytes(),
                         read_pack(self.root / "editions", 1), self.server.server_port)

    def offer(self, version=2):
        doc = publish(self.root, version)
        self.app.step()
        self.assertEqual(self.app.phase, "available")
        return doc["sha256"]

    def test_consent_apply_restart_rollback(self):
        app = self.app
        app.step()
        self.assertEqual(app.phase, "idle")
        for initial, target in ((1, 2), (2, 3), (3, 1)):
            key = self.offer(target)
            app.step()
            self.assertFalse((app.cache / key).exists())
            app.command("install", key)
            app.step()
            self.assertEqual(app.phase, "staged")
            self.assertEqual(self.restart().active[0]["version"], initial)
            app.command("accept", key)
            self.assertEqual(self.restart().active[0]["version"], target)

    def test_public_server_has_no_signing_key(self):
        public = self.root / "public"
        export_public(self.root, public)
        self.assertEqual({p.name for p in public.iterdir()},
                         {"public.bin", "objects", "releases", "channel.json"})
        self.assertFalse(list(public.rglob("*.key")))
        with self.assertRaises(ValueError):
            initialize(public)
        with self.assertRaises(FileExistsError):
            export_public(self.root, public)
        self.server.root = public
        for version in (2, 3, 1):
            key = publish(public, version)["sha256"]
            self.app.step()
            self.app.command("install", key)
            self.app.step()
            self.app.command("accept", key)
            self.assertEqual(self.restart().active[0]["version"], version)

    def test_public_corruption_preserves_channel(self):
        public = self.root / "public"
        export_public(self.root, public)
        previous = (public / "channel.json").read_bytes()
        key = publish(self.root, 2)["sha256"]
        (public / "objects" / key).write_bytes(b"damaged")
        with self.assertRaises(ValueError):
            publish(public, 2)
        shutil.copyfile(public / "releases/1.json", public / "releases/3.json")
        with self.assertRaises(ValueError):
            publish(public, 3)
        self.assertEqual(previous, (public / "channel.json").read_bytes())

    def test_reject_stays_installed(self):
        key = self.offer()
        self.app.command("install", key)
        self.app.step()
        self.app.command("reject", key)
        self.assertEqual(self.app.active[0]["version"], 1)
        self.assertFalse(self.app.pointer.exists())

    def test_signature(self):
        initialize(self.root / "other")
        (self.root / "signing.key").write_bytes((self.root / "other" / "signing.key").read_bytes())
        (self.root / "public.bin").write_bytes((self.root / "other" / "public.bin").read_bytes())
        publish(self.root, 2)
        self.app.step()
        self.assertEqual(self.app.phase, "idle")
        self.assertIsNone(self.app.wanted)

    def test_bad_content_and_repair(self):
        key = self.offer()
        file = self.root / "objects" / key
        data = file.read_bytes()
        file.write_bytes(data[:-1]+bytes([data[-1]^1]))
        self.app.command("install", key)
        self.app.step()
        self.assertEqual(self.app.phase, "error")
        self.assertFalse(self.app.pointer.exists())
        file.write_bytes(data)
        self.app.command("install", key)
        self.app.step()
        self.assertEqual(self.app.phase, "staged")

    def test_real_pause_and_range(self):
        key = self.offer(3)
        self.server.rate = 131072
        self.app.command("install", key)
        worker = threading.Thread(target=self.app.step)
        worker.start()
        for _ in range(80):
            if self.app.received:
                break
            time.sleep(.01)
        self.app.command("pause", key)
        worker.join(3)
        offset = self.app.received
        self.assertGreater(offset, 0)
        self.assertEqual((self.app.cache / (key+".partial")).stat().st_size, offset)
        self.server.rate = 0
        self.app.command("install", key)
        self.app.step()
        self.assertIn("HTTP 206 offset="+str(offset), (self.app.cache/"install.log").read_text())
        self.assertEqual(self.app.phase, "staged")

    def test_replaced_offer_and_private_files(self):
        stale = self.offer(2)
        self.offer(3)
        self.app.command("install", stale)
        self.assertEqual(self.app.phase, "available")
        for path in ("/select/3", "/signing.key", "/editions/2.png", "/objects/../signing.key"):
            conn = http.client.HTTPConnection("127.0.0.1", self.server.server_port, timeout=2)
            conn.request("GET", path)
            self.assertEqual(conn.getresponse().status, 404)
            conn.close()


if __name__ == "__main__":
    unittest.main()
