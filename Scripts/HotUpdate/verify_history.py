"""Same-path .ucas experiment with an independent byte-for-byte reconstruction hash."""
import argparse
import hashlib
from pathlib import Path
from time import perf_counter
from format_eg import pieces, digest, encode, atomic, require


def measure(old, new, output):
    report = dict(old=digest(old), new=digest(new), samples=[])
    for _ in range(3):
        for fixed in (65536, 97078, 0):
            start = perf_counter()
            lookup = {k: pos for k, pos, data in pieces(old, fixed)}
            h = hashlib.sha256()
            used = count = 0
            with old.open('rb') as source:
                for key, _, raw in pieces(new, fixed):
                    count += 1
                    if key in lookup:
                        source.seek(lookup[key])
                        h.update(source.read(len(raw)))
                        used += len(raw)
                    else:
                        h.update(raw)
            require(h.hexdigest() == report['new'], '重建哈希与目标不同')
            report['samples'].append(dict(fixed=fixed, blocks=count, oldBytes=used,
                newBytes=new.stat().st_size-used, seconds=round(perf_counter()-start,3), sha256ok=True))
    atomic(output, encode(report))


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for field in ('old', 'new', 'output'):
        p.add_argument(field, type=Path)
    a = p.parse_args()
    measure(a.old, a.new, a.output)
