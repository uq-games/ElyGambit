"""Compare four update strategies in fresh processes. Network totals are measured separately."""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import time

import psutil
import zstandard as zstd

from format_eg import digest, pieces, atomic, encode


def measure(mode, source, target):
    proc = psutil.Process()
    start, cpu0, io0 = time.perf_counter(), time.process_time(), proc.io_counters()
    raw = payload = kept = total = 0
    compressor = zstd.ZstdCompressor(level=3)
    files = sorted(p for p in target.rglob('*') if p.is_file())
    old = sorted(p for p in source.rglob('*') if p.is_file())
    if mode in ('full', 'files'):
        hashes = set() if mode == 'full' else {digest(p) for p in old}
        for path in files:
            size = path.stat().st_size
            total += size
            if digest(path) in hashes:
                kept += size
                continue
            raw += size
            with path.open('rb') as stream:
                payload += sum(len(buf) for buf in compressor.read_to_iter(stream))
    else:
        fixed = 65536 if mode == 'fixed' else 0
        inventory = {k for p in old for k,_,_ in pieces(p, fixed)}
        seen = set()
        for path in files:
            for key, _, data in pieces(path, fixed):
                total += len(data)
                if key in inventory:
                    kept += len(data)
                elif key not in seen:
                    raw += len(data)
                    payload += len(compressor.compress(data))
                    seen.add(key)
    io = proc.io_counters()
    return dict(mode=mode, total=total, reuse=kept, raw=raw, zstd=payload,
                seconds=round(time.perf_counter()-start,3), cpu_seconds=round(time.process_time()-cpu0,3),
                peak_rss=proc.memory_info().peak_wset, read_bytes=io.read_bytes-io0.read_bytes,
                write_bytes=io.write_bytes-io0.write_bytes)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('target', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--child')
    a = parser.parse_args()
    if a.child:
        print(json.dumps(measure(a.child, a.source, a.target)))
    else:
        result = []
        for trial in range(3):
            for name in ['full', 'files', 'fixed', 'cdc']:
                command = [sys.executable, __file__, a.source, a.target, a.output, '--child', name]
                row = json.loads(subprocess.check_output(command))
                row['trial'] = trial + 1
                result.append(row)
                atomic(a.output, encode(result))
                print(row, flush=True)
