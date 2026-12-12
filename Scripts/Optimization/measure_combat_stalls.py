"""Read UE CSV Profiler timing scopes, including counters first seen mid-capture."""

import argparse
import csv
import math
from pathlib import Path


def read_frames(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        rows = list(csv.reader(stream))
    if len(rows) < 2 or "FrameTime" not in rows[0]:
        raise ValueError(f"{path}: expected UE CSV Profiler output")
    header = rows.pop(0)
    if rows[-1] and rows[-1][0].startswith("["):
        metadata = rows.pop()
        flags = dict(zip(metadata[::2], metadata[1::2]))
        if flags.get("[HasHeaderRowAtEnd]") == "1":
            if not rows or rows[-1][:len(header)] != header:
                raise ValueError(f"{path}: missing or inconsistent closing header")
            header = rows.pop()
    if not rows or any(len(row) > len(header) for row in rows):
        raise ValueError(f"{path}: missing frames or incomplete column names")
    return header, rows


def report(directory, start, end):
    path = directory / "engine.csv"
    header, rows = read_frames(path)
    timer = header.index("FrameTime")
    elapsed = 0.0
    selected = []
    for frame, row in enumerate(rows):
        if timer >= len(row):
            raise ValueError(f"{path}: missing timing at frame {frame}")
        duration = float(row[timer])
        if not math.isfinite(duration) or duration <= 0:
            raise ValueError(f"{path}: invalid timing at frame {frame}")
        if start <= elapsed < end:
            selected.append((elapsed, row))
        elapsed += duration / 1000
    if not selected or (math.isfinite(end) and elapsed < end):
        raise ValueError(f"{path}: requested interval not captured ({elapsed:.3f}s)")
    print(f"{directory.name}  {len(selected)} frames  {start:g} to {min(end, elapsed):.3f}s")
    scopes = ["GameThreadTime", "GPUTime", "Exclusive/GameThread/AsyncLoading",
              "Exclusive/GameThread/GarbageCollection"]
    scopes.extend(name for name in header if name.startswith("EGStage/GameThread/"))
    for scope in scopes:
        if scope not in header:
            print(f"  {scope}  not recorded")
            continue
        index = header.index(scope)
        # Rows emitted before a scope was introduced have no sample for it.
        samples = [(float(row[index]), t) for t, row in selected if index < len(row) and row[index]]
        if not samples:
            print(f"  {scope}  not recorded in interval")
            continue
        peak, time = max(samples)
        total = sum(v for v, _ in samples)
        print(f"  {scope}  peak {peak:.3f}ms at {time:.3f}s  total {total:.3f}ms")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directories", nargs="+", type=Path)
    parser.add_argument("--start", type=float, default=0)
    parser.add_argument("--end", type=float, default=math.inf)
    args = parser.parse_args()
    if not 0 <= args.start < args.end:
        parser.error("expected 0 <= start < end")
    for folder in args.directories:
        report(folder, args.start, args.end)
