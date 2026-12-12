import json
from pathlib import Path
import random
from tempfile import TemporaryDirectory
import threading
import unittest
from unittest.mock import patch

from cryptography.exceptions import InvalidSignature
from format_eg import atomic, encode, sha, safe_path, verify
from publish import config, create_key, publish, server
from updater import Client, validate, exclusive


class PatchTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = root = Path(tmp.name)
        create_key(root)
        self.web = root / 'web'
        self.key = (root / 'public.bin').read_bytes()
        self.svc = server(root, 0)
        threading.Thread(target=self.svc.serve_forever, args=(.02,), daemon=True).start()
        self.addCleanup(self.svc.server_close)
        self.addCleanup(self.svc.shutdown)
        self.client = Client(root/'中文 安装', self.key, port=self.svc.server_port)
        self.source = root/'old'
        self.common = random.Random(42).randbytes(1_100_000)
        self.package(1)
        self.base = (root/'build-1.json').read_bytes()
        self.client.bootstrap(self.source, self.base)
        self.package(2)

    def package(self, serial):
        release = self.root / ('old' if serial == 1 else 'new')
        files = {'RELEASE-METADATA.json': encode(dict(project='ElyGambit', configuration='Shipping',
                 version=f'1.0.0-rc{serial}', platform='Win64')), 'ElyGambit.exe': b'exe',
                 'empty': b'', 'data/main.ucas': bytes([serial])*3000 + self.common,
                 'old.txt' if serial == 1 else 'new.txt': random.Random(serial).randbytes(3200000)}
        for name, raw in files.items():
            file = release / ('启动游戏.exe' if serial == 1 and name == 'ElyGambit.exe' else name)
            atomic(file, raw)
        atomic(release/'SHA256SUMS.txt', ''.join(f'{sha(raw)}  {k}\n' for k,raw in files.items()).encode())
        publish(self.root, release, serial, 'test')

    def test_update_and_rollback(self):
        c = self.client
        stats = c.update()
        self.assertLess(stats['raw'], stats['installed'])
        validate(*c.installed())
        self.assertFalse((c.installed()[0]/'old.txt').exists())
        self.assertEqual(c.update()['payload'], 0)
        c.rollback()
        validate(*c.installed())
        self.assertEqual(c.installed()[1]['serial'], 1)
        atomic(self.web/'manifest.json', self.base)
        with self.assertRaises(ValueError):
            c.update()

    def test_interruption_and_resume(self):
        c = self.client
        def pause(phase, done, total):
            if phase == '下载补丁' and 0 < done < total:
                c.cancel.set()
        c.progress = pause
        with self.assertRaises(InterruptedError):
            c.update()
        self.assertEqual(c.installed()[1]['serial'], 1)
        validate(*c.installed())
        c.progress = lambda *args: None
        result = c.update()
        self.assertGreater(result['resumed'], 0)
        self.assertEqual(result['payload'] + result['resumed'], result['compressed'])

    def test_repair(self):
        c = self.client
        c.update()
        (c.installed()[0]/'data/main.ucas').write_bytes(b'broken')
        c.update()
        validate(*c.installed())
        c.rollback()
        self.assertEqual(c.installed()[1]['serial'], 1)

    def test_corrupt_server_and_retries(self):
        c = self.client
        doc, _ = c.check()
        pack = self.web / (doc['pack']+'.pack')
        with pack.open('r+b') as f:
            f.seek(doc['blocks'][doc['files']['new.txt']['parts'][0]][0])
            f.write(b'bad!')
        with self.assertRaises(Exception):
            c.update()
        self.assertGreaterEqual(c.stats['requests'], 3)
        self.assertEqual(c.installed()[1]['serial'], 1)
        validate(*c.installed())

    def test_signature_and_paths(self):
        forged = json.loads(self.base)
        forged['manifest']['version'] = 'test'
        with self.assertRaises(InvalidSignature):
            verify(encode(forged), self.key)
        for name in ['../x','/x','C:/x','x:y','NUL.txt','x.','a//b',r'x\y']:
            with self.assertRaises(ValueError):
                safe_path(self.root, name)

    def test_busy_and_disk(self):
        c = self.client
        with exclusive(c.root), self.assertRaises(OSError):
            c.update()
        with patch.object(c, 'idle', side_effect=[None, RuntimeError('busy')]), self.assertRaises(RuntimeError):
            c.update()
        with patch('updater.shutil.disk_usage') as usage, self.assertRaises(ValueError):
            usage.return_value.free = 0
            c.update()
        self.assertEqual(c.installed()[1]['serial'], 1)

    def test_config(self):
        config(self.root, 6, 1)
        config(self.root, 8, 2)
        for gold,rev in [(6,2),(-1,3),(100,3),(True,3),(4.5,3),(9,2**31)]:
            with self.assertRaises(ValueError):
                config(self.root, gold, rev)
        self.assertEqual(json.loads((self.web/'config.json').read_bytes())['startingGold'],8)


if __name__ == '__main__':
    unittest.main()
