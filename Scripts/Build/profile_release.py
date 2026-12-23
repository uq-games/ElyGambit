"""Summarize real frame receipts (PIE or packaged). Never discard outliers or replace a missing counter with zero."""
import argparse
import bisect
import collections
import csv
import datetime
import json
import math
import itertools
from pathlib import Path
import re

MIB = 1024 ** 2


def group(rows, selector):
    groups = collections.defaultdict(list)
    for r in rows:
        groups[selector(r)].append(r)
    return dict(groups)


def timing(rows):
    # The interval ends at this sample. Include the first sample at each phase transition.
    times = sorted(r["ms"] for r in rows if r["ms"] > 0)
    if not times:
        return {"frames": 0}
    return dict(frames=len(times), seconds=round(sum(times) / 1000, 3),
                fps=round(1000 * len(times) / sum(times), 2), max_ms=round(times[-1], 3),
                **{f"p{q}_ms": round(times[math.ceil(q / 100 * len(times)) - 1], 3) for q in (50, 95, 99)},
                over_60=sum(v > 60 for v in times), over_100=sum(v > 100 for v in times),
                max_load_ms=max(r["load_ms"] for r in rows), requests=sum(r["requests"] for r in rows),
                paths=sum(r["paths"] for r in rows), prepared=sum(r["prepared"] for r in rows))


def frame_rows(path):
    with path.open(encoding="utf-8-sig", newline="") as stream:
        for data in csv.DictReader(stream):
            if None in data.values():
                raise ValueError("Incomplete recording: " + str(path))
            row = {k: v.split("::")[-1] if k in ("phase", "scene") else
                   (float(v) if k in ("ms", "load_ms", "time", "gc_duration_ms") else int(v)) for k, v in data.items()}
            yield row


def memory(path):
    with path.open(encoding="utf-8-sig") as stream:
        textures = list(csv.DictReader(stream))
    # Textures.csv is restricted to the project mount by the PIE fixture.
    groups = group(textures, lambda r: r["path"].split("/")[3] if r["path"].startswith("/Game/Assets/") else "Other")
    size = lambda rows: round(sum(int(r["resident_bytes"]) for r in rows) / MIB, 3)
    return dict(count=len(textures), resident_mib=size(textures),
                resident_bytes=sum(int(t["resident_bytes"]) for t in textures),
                ui_bytes=sum(int(t["resident_bytes"]) for t in groups.get("UI", [])),
                by_category_mib={k: size(v) for k, v in groups.items()},
                formats={k: dict(collections.Counter(r["format"] for r in v)) for k, v in groups.items()},
                largest=[(r["path"], round(int(r["resident_bytes"]) / MIB, 3))
                         for r in sorted(textures, key=lambda t: -int(t["resident_bytes"]))[:20]])


def compile_events(log, rows):
    if not log.exists():
        return None
    # Unreal log stamps are UTC; match to the adjacent game-thread sample.
    events = []
    stamps = [r["utc_ticks"] for r in rows]
    for line in log.read_text("utf8", errors="replace").splitlines():
        if "LogNiagara: Compiling System" not in line or "LogAutomationController:" in line:
            continue
        match = re.match(r"^\[(\d{4}\.\d\d\.\d\d-\d\d\.\d\d\.\d\d):(\d+)]", line)
        if not match:
            continue
        tick = datetime.datetime.strptime(match[1], "%Y.%m.%d-%H.%M.%S") - datetime.datetime(1, 1, 1)
        stamp = (tick.days * 86400 + tick.seconds) * 10000000 + int(match[2]) * 10000
        if not stamps[0] <= stamp <= stamps[-1]:
            continue
        i = bisect.bisect_left(stamps, stamp)
        current = rows[i]
        events.append(dict(phase=current["phase"], frame=current["frame"], previous=rows[max(0, i - 1)]["phase"],
                           system=line.split("Compiling System ", 1)[1].split(" took")[0].split(".")[-1]))
    return events


def summarize(folder, mode):
    paths = sorted(folder.glob("RunFrames-*.csv"), key=lambda f: f.stat().st_mtime)
    rows = []
    worlds = []
    for path in paths:
        seq = list(frame_rows(path))
        if not seq:
            continue
        gaps = [(a["frame"], b["frame"]) for a, b in zip(seq, seq[1:]) if b["frame"] != a["frame"] + 1]
        worlds.append(dict(file=path.name, frames=len(seq), gaps=len(gaps), first_gaps=gaps[:8]))
        rows.extend(seq)
    rows.sort(key=lambda r: r["utc_ticks"])
    if not rows:
        raise ValueError(f"No -EGMeasure data in {folder}")
    by_phase = group(rows, lambda r: r["phase"])
    tasks = {phase: timing(items) for phase, items in by_phase.items()}
    timings = {key: timing(items) for key, items in group(rows, lambda r: str(r["stage"])+"-"+r["phase"]).items()}
    segments = []
    last = None
    for r in rows:
        key = (r["stage"], r["scene"], r["phase"])
        if key != last:
            segments.append([])
        last = key
        segments[-1].append(r)
    trace = [dict(scene=g[0]["scene"], phase=g[0]["phase"], stage=g[0]["stage"], frame=g[0]["frame"],
                  utc=g[0]["utc_ticks"], **timing(g)) for g in segments]
    stats = dict(mode=mode, worlds=worlds, samples=len(rows), resolution=dict(collections.Counter(
        f"{r['width']}x{r['height']}" for r in rows)), phases=tasks, stages=timings, transitions=trace)
    for name in ("used_local", "budget_local", "demoted", "ram", "virtual", "rhi_texture_bytes", "over_bytes", "pool_bytes"):
        stats[name + "_peak_mib"] = round(max(r[name] for r in rows) / MIB, 3)
    if "project_texture_bytes" in rows[0]:
        samples = [next(block) for key, block in itertools.groupby(rows, key=lambda r: r["memory_sample"])]
        busiest = max(samples, key=lambda r: r["project_texture_bytes"])
        stats["project_textures"] = dict(samples=len(samples), interval_seconds=0.5,
            resident_peak_mib=round(busiest["project_texture_bytes"] / MIB, 3),
            texture_count=busiest["project_texture_count"], stage=busiest["stage"], phase=busiest["phase"],
            frame=busiest["frame"], by_phase_peak_mib={
                phase: round(max(r["project_texture_bytes"] for r in section) / MIB, 3)
                for phase, section in group(samples, lambda r: r["phase"]).items()})
    if "gc_duration_ms" in rows[0]:
        stats["gc_updates"] = [{k: r[k] for k in ("frame", "stage", "phase", "ms", "gc_duration_ms", "time")}
                               for r in rows if r["gc_duration_ms"] != 0]
    stats["streaming_off"] = sum(not r["streaming"] for r in rows)
    observed = [r for r in rows if r["over_bytes"] >= 0]
    stats["streaming_stat_frames"] = len(observed)
    stats["over_budget_frames"] = sum(r["over_bytes"] > 0 for r in observed) if observed else None
    if not observed:
        stats["over_bytes_peak_mib"] = None
    usable = [r for r in rows if r["used_local"] > 0 and r["budget_local"] > 0 and r["ram"] > 0]
    stats["hardware_frames"] = len(usable)
    stats["gpu_sources"] = dict(collections.Counter({1: "RHI", 2: "DXGI"}.get(r.get("gpu_source"), "unidentified")
                                                     for r in usable))
    stats["adapters"] = sorted({f"{r['gpu_vendor']:04x}:{r['gpu_device']:04x}" for r in usable
                                if "gpu_vendor" in r and "gpu_device" in r})
    stats["device_min_spare_mib"] = (round(min(r["budget_local"] - r["used_local"] for r in usable) / MIB, 3)
                                      if usable else None)
    stats["device_excess_frames"] = sum(r["used_local"] > r["budget_local"] > 0 for r in rows)
    if "capacity" in rows[0]:
        capacity = [r for r in rows if r["capacity"] > 0 and r["reserve"] >= 0 and
                    r["streamable_full"] >= 0 and r["streamed_bytes"] >= 0]
        stats["capacity_frames"] = len(capacity)
        if capacity:
            minimum = min(r["capacity"] - r["reserve"] for r in capacity)
            peak = max(r["streamed_bytes"] for r in capacity) + max(r["streamable_full"] for r in capacity)
            stats["streaming_bound"] = dict(min_after_reserve_mib=round(minimum / MIB, 3),
                rhi_streamed_peak_mib=round(max(r["streamed_bytes"] for r in capacity) / MIB, 3),
                all_lods_peak_mib=round(max(r["streamable_full"] for r in capacity) / MIB, 3),
                assets_peak=max(r["streamable_count"] for r in capacity), worst_spare_bytes=minimum-peak,
                worst_spare_mib=round((minimum - peak) / MIB, 3),
                sample_seconds=0.5)
    stats["demoted_frames"] = sum(r["demoted"] > 0 for r in rows)
    stats["drag_frames"] = sum(r["drag"] for r in rows)
    stats["drag_work"] = sum(r["drag"] and (r["load_ms"] > 0 or r["requests"] > 0 or r["prepared"] > 0) for r in rows)
    settlements = [g for g in segments if g[0]["phase"] == "Settlement"]
    settlement_rows = by_phase.get("Settlement", [])
    stats["settlement_work"] = sum(any(r[k] > 0 for k in ("load_ms", "requests", "paths", "prepared"))
                                  for r in settlement_rows)
    # Project calls are independently observed at the engine hooks. An editor can also observe
    # all package completions including imports. Missing counters are never treated as zero.
    probes = ("async_calls", "sync_calls", "project_packages", "synchronous_packages")
    def observed_sum(items, key):
        return sum(r[key] for r in items) if items and all(r.get(key, -1) >= 0 for r in items) else None
    stats["engine_load"] = dict(all={k: observed_sum(rows, k) for k in probes},
                                settlement={k: observed_sum(settlement_rows, k) for k in probes})
    stats["settlement_slow_stages"] = []
    for interval in settlements:
        # Enforce against unrounded intervals, including the transition into settlement.
        ms = [r["ms"] for r in interval if r["ms"] > 0]
        if not ms or max(ms) >= 60 or 1000 * len(ms) < 45 * sum(ms):
            stats["settlement_slow_stages"].append(interval[0]["stage"])
    stats["load_ceiling"] = {}
    for lane, frames, limit in [("Menu", [r for r in rows if r["scene"] == "Menu"], 4.0),
                                ("Reward", by_phase.get("Reward", []), 2.5),
                                ("Preparation", by_phase.get("Preparation", []), 2.5)]:
        stats["load_ceiling"][lane] = dict(limit_ms=limit, frames=len(frames),
            violations=sum(r["load_ms"] > limit for r in frames),
            max_ms=max((r["load_ms"] for r in frames), default=None))
    events = compile_events(folder / "automation.log", rows)
    if events is not None:
        stats["niagara_by_phase"] = dict(collections.Counter(e["phase"] for e in events))
        stats["settlement_compiles"] = [e for e in events if "Settlement" in (e["phase"], e["previous"])]
        log = (folder / "automation.log").read_text("utf8", errors="replace")
        counts = re.findall(r"LogTemp: Display: EG load request stage=\d+ paths=(\d+) phase=EEGRunPhase::(\w+)", log)
        dispatched = [r for r in rows if r["phase"] != "Inactive"]
        stats["preload_crosscheck"] = dict(log_requests=len(counts), log_paths=sum(int(n) for n, _ in counts),
            samples_requests=sum(r["requests"] for r in dispatched), samples_paths=sum(r["paths"] for r in dispatched),
            settlement_requests=sum(phase == "Settlement" for n, phase in counts))
        stats["pool_messages"] = sum(bool(re.search(r"(texture streaming pool over budget|video memory usage is overbudget)", line, re.I))
                                     for line in log.splitlines())
    if (folder / "Textures.csv").is_file():
        stats["textures"] = memory(folder / "Textures.csv")
    spikes = [r for r in rows if r["ms"] > 60 or r["load_ms"] > 2.5]
    with (folder / "spikes.csv").open("w", encoding="utf8", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(spikes)
    failed = []
    if len(usable) != len(rows):
        failed.append("missing graphics measurements")
    if any(world["gaps"] for world in worlds):
        failed.append("non-contiguous world recording")
    if (stats["streaming_off"] or stats["over_budget_frames"] or stats["demoted_frames"]
            or stats["device_excess_frames"]):
        failed.append("graphics memory")
    if not observed or (len(observed) != len(rows) and any(r["streaming"] and r["over_bytes"] < 0 for r in rows)):
        check = stats.get("streaming_bound", {})
        if stats.get("capacity_frames") != len(rows) or not check.get("assets_peak") or check.get("worst_spare_bytes", -1) < 0:
            failed.append("unverified streaming capacity")
    counts = stats.get("preload_crosscheck", {})
    if "project_textures" in stats:
        measured = stats["project_textures"]
        if not measured["texture_count"] or max(r["project_texture_bytes"] for r in rows) > 240 * MIB:
            failed.append("project texture peak")
    if stats.get("pool_messages"):
        failed.append("graphics budget log")
    if mode == "timing" and counts and (counts["log_paths"], counts["log_requests"]) != (
            counts["samples_paths"], counts["samples_requests"]):
        failed.append("incomplete preload trace")
    if stats["settlement_work"] or stats.get("settlement_compiles") or counts.get("settlement_requests"):
        failed.append("settlement load")
    if any(stats["engine_load"]["settlement"].values()):
        failed.append("settlement project packages")
    if mode in ("timing", "standalone") and settlements:
        required_probes = probes if mode == "timing" else probes[:2]
        if any(stats["engine_load"]["settlement"][k] is None for k in required_probes):
            failed.append("missing engine load evidence")
        if mode == "timing" and not stats["engine_load"]["all"]["project_packages"]:
            failed.append("empty package probe")
        if stats["settlement_slow_stages"]:
            failed.append("settlement timing")
    if stats["drag_work"] or any(entry["violations"] for entry in stats["load_ceiling"].values()):
        failed.append("scheduling")
    if mode == "timing":
        if not counts:
            failed.append("missing load log")
        if any((folder.glob("*.png"))):
            failed.append("screenshots in measurement")
        if not all(tasks.get(k, {}).get("frames") for k in ("Combat", "Preparation", "Settlement")):
            failed.append("missing play phases")
        textures = stats.get("textures")
        if not textures or textures["resident_bytes"] > 240*MIB or not 0 < textures["ui_bytes"] <= 60*MIB:
            failed.append("resident textures")
        if stats["resolution"] != {"1920x1080": len(rows)}:
            failed.append("resolution")
        if not stats["drag_frames"]:
            failed.append("missing drag")
    if mode in ("timing", "standalone") and tasks.get("Preparation", {}).get("over_100", 0):
        failed.append("preparation over 100 ms")
    stats["failed_checks"] = failed
    (folder / "profile.json").write_text(json.dumps(stats, indent=2, ensure_ascii=False)+"\n", "utf8")
    print(folder, "frames", len(rows), "over", stats["over_budget_frames"], "demoted", stats["demoted_frames"],
          "resident", stats.get("textures", {}).get("resident_mib"), "checks", failed)
    for phase in ("Preparation", "Combat", "Settlement"):
        if phase in tasks:
            print(phase, tasks[phase])
    return stats


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path)
    parser.add_argument("--mode", choices=["capture", "timing", "standalone"], required=True)
    parser.add_argument("--strict", action="store_true")
    opts = parser.parse_args()
    result = summarize(opts.folder, opts.mode)
    if opts.strict and result["failed_checks"]:
        raise SystemExit(1)
