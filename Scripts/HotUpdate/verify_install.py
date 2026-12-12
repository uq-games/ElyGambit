"""Exercise the real HTTP path on an isolated copy. No writes to the input versions."""
import argparse
import json
from pathlib import Path
import tempfile
import threading
import time

import psutil

from format_eg import PORT, atomic, encode, require
from updater import Client, validate


def exercise(base, publisher, evidence, serial, port=PORT):
    public = (publisher/'public.bin').read_bytes()
    with tempfile.TemporaryDirectory(dir=evidence) as tmp:
        client = Client(Path(tmp), public, port=port)
        client.bootstrap(base, (publisher/f'build-{serial}.json').read_bytes())
        active = client.state()['active']
        report = {}
        proc = psutil.Process()
        started = time.perf_counter()
        cpu = time.process_time()
        io = proc.io_counters()
        result = client.update()
        result.update(seconds=round(time.perf_counter()-started,3), cpu_seconds=round(time.process_time()-cpu,3),
                      peak_rss=proc.memory_info().peak_wset, read_bytes=proc.io_counters().read_bytes-io.read_bytes,
                      write_bytes=proc.io_counters().write_bytes-io.write_bytes)
        require(client.state()['active'] != active, '服务端没有新版本')
        report['update'] = result
        folder, target = client.installed()
        validate(folder, target)
        report['verifiedFiles'] = len(target['files'])
        report['target'] = target['version']
        report['bytesIncludingManifest'] = result['manifest'] + result['payload']
        report['sizes'] = {k:v['size'] for k,v in target['files'].items()}
        report['secondCheck'] = client.update()
        require(report['secondCheck']['payload'] == 0, '重复下载')
        client.rollback()
        require(client.state()['active'] == active, '未恢复旧版')
        validate(*client.installed())
        report['rollback'] = True
        def interrupt(label, done, total):
            if label == '下载补丁' and total//5 <= done < total:
                client.cancel.set()
        client.progress = interrupt
        try:
            client.update()
            raise AssertionError('未能中断')
        except InterruptedError:
            require(client.state()['active'] == active, '旧版已失效')
        report['interrupted'] = client.stats
        client.progress = lambda *args: None
        report['resume'] = client.update()
        require(report['resume']['resumed'] > 0, '恢复时未复用块')
        validate(*client.installed())
        atomic(evidence/'http.json', encode(report))
        print(json.dumps({k:v for k,v in report.items() if k != 'sizes'}, indent=2))


def local_pair(base, target, evidence):
    """Run an isolated end-to-end test with two already extracted builds."""
    from publish import create_key, publish, server
    with tempfile.TemporaryDirectory(dir=evidence) as tmp:
        publisher = Path(tmp)
        create_key(publisher)
        publish(publisher, base, 1, 'rc1')
        publish(publisher, target, 2, 'rc2')
        with server(publisher, 0) as service:
            thread = threading.Thread(target=service.serve_forever, daemon=True)
            thread.start()
            try:
                exercise(base, publisher, evidence, 1, service.server_port)
            finally:
                service.shutdown()
                thread.join()


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('base', type=Path)
    p.add_argument('publisher', type=Path, help='Publisher directory, or extracted target with --local-pair')
    p.add_argument('evidence', type=Path)
    p.add_argument('--serial', type=int, default=1)
    p.add_argument('--local-pair', action='store_true')
    args = p.parse_args()
    args.evidence.mkdir(parents=True, exist_ok=True)
    if args.local_pair:
        local_pair(args.base, args.publisher, args.evidence)
    else:
        exercise(args.base, args.publisher, args.evidence, args.serial)
