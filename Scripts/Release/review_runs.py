"""Cross-check four independent unscreened campaigns against inputs, frames and settlement traces."""
from __future__ import annotations

import argparse
import hashlib
import json
from itertools import groupby
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Build"))
import profile_release as perf  # noqa: E402
import verify_showdown  # noqa: E402


def check(value, why):
    if not value:
        raise ValueError(why)


def receipt(root: Path, scenario: str):
    report = json.loads((root / "Automation/index.json").read_text("utf-8-sig"))
    check(len(report["tests"]) == 1 and not any(report[k] for k in ("failed", "notRun", "inProcess"))
          and report["succeeded"] + report.get("succeededWithWarnings", 0) == 1, root)
    test = report["tests"][0]
    check(test["fullTestPath"] == "ElyGambit.Integration.FullFlow." + scenario and
          test["state"] == "Success" and test["errors"] == 0, scenario)
    warnings = [entry["event"]["message"] for entry in test["entries"] if entry["event"]["type"] == "Warning"]
    check(len(warnings) == test["warnings"] and all(s.startswith((
        "LogAudioMixerWasapi: Sample rate mismatch. Engine sample rate:",
        "LogAudioMixerWasapi: Device level sample rate conversion will be used.")) for s in warnings), warnings)
    return warnings


def check_overflow(events):
    readings = re.findall(r"OVERFLOW_UI=checked gap=([\d.]+) y=([\d.]+?)\.\.([\d.]+) cards=([\d.]+)", events)
    check(len(readings) == 1, "missing or duplicate overflow geometry")
    gap, top, bottom, cards = map(float, readings[0])
    check(gap >= 12 and 0 < top < bottom <= cards, "overlapping hand warning")
    return dict(gap=gap, top=top, bottom=bottom, cards=cards)


def audit(root, label):
    retry = label == "Retry"
    scenario = "Retry" if retry else "Natural"
    route = "OriginFlower" if retry else label
    warnings = receipt(root, scenario)
    inputs = ["Automation/index.json", "automation.log", "outcome.json", "profile.json", "showdown.json", "Textures.csv"]
    answer, stats, verdict = [json.loads((root / f).read_text("utf-8-sig")) for f in inputs[2:5]]
    check(answer["Route"] == route and answer["Scenario"] == scenario and answer["VictoryAndRestart"] is True
          and answer["Seed"] == 110500, answer)
    wanted = list(range(1, 8)) + ([7] if retry else [])
    check(list(map(int, answer["Receipts"])) == wanted, answer)
    log = (root / "automation.log").read_text("utf-8-sig", errors="replace")
    events = "\n".join(line.split("LogTemp: Display: EG PIE ", 1)[1] for line in log.splitlines()
                       if "LogTemp: Display: EG PIE " in line)
    rounds = verify_showdown.checked_rounds(log, scenario)
    check(rounds == verdict["rounds"], "showdown mismatch")
    records = re.findall(r"receipt=(\d+) won=(\d) elapsed=[\d.]+ gold=\d+ corruption=(\d+) impacts=(\d+)", events)
    check([int(x[0]) for x in records] == wanted and [int(x[1]) for x in records] ==
          [s["win"] for s in rounds] and int(records[-1][1]) == 1, records)
    choices = re.findall(r"reward=(\w+) stage=6\b", events)
    check(choices == (["Story"] if retry else []) + [route], choices)
    if retry:
        check_overflow(events)
        check(events.count("STORY=checked saved=2 gifts=9 hand=11 limit=10 warning=1") == 1 and
              len(re.findall(r"OVERFLOW=checked hand=10 gold=\d+", events)) == 1, "no hand overflow")
        check(records[-2][1] == "0" and events.count("RETRY=checked stage=6 restored_inventory_rewards_receipts") == 1,
              "no verified rollback")
    if route == "OriginFlower":
        check("TRANSFORMATION=decoded_paused_resumed" in events, "no media resume")
    check(events.count("OUTCOME=natural_victory stage=7 route=" + route) == 1
          and events.count("ROUND_TRIP=checked stage=1") == 1 and events.count("MENU_RETURN=checked") == 1,
          "missing win or return")
    seal = re.findall(r"SEAL=checked reward=(\w+) held=([\d.]+) observed=([\d.]+)", events)
    check(len(seal) == 1 and float(seal[0][1]) >= 1.065 and .15 <= float(seal[0][2]) <= .35 and
          re.findall(r"HOLD=checked reward=(\w+) stage=2\b", events) == [seal[0][0]], seal)
    order = re.findall(r"INPUT=checked orders=([1-9]\d*) merges=(\d+) meters=1 hits=1", events)
    check(len(order) == 1, order)
    check(stats["mode"] == "timing" and stats["failed_checks"] == [] and not any(root.glob("*.png")), root)
    files = sorted(root.glob("RunFrames-*.csv"), key=lambda f: f.stat().st_mtime)
    inputs.extend(f.name for f in files)
    rows = [r for f in files for r in perf.frame_rows(f)]
    check(rows and len(rows) == stats["samples"] == stats["streaming_stat_frames"] and
          all(r["streaming"] and r["stats"] and (r["width"], r["height"]) == (1920, 1080)
              and r["over_bytes"] == r["demoted"] == 0 and r["budget_local"] >= r["used_local"] > 0
              and (r["providers"], r["baseline_verified"], r["revision"]) == (1, 1, 0)
              for r in rows), "missing frame, patch or GPU coverage")
    check(json.loads(json.dumps(perf.memory(root/"Textures.csv"))) == stats["textures"],
          "changed texture snapshot")
    phases = {k: perf.timing(v) for k, v in perf.group(rows, lambda r: r["phase"]).items()}
    check(stats["phases"] == phases and stats["settlement_slow_stages"] == [] and not stats["settlement_work"]
          and all(val == 0 for val in stats["engine_load"]["settlement"].values()), "bad timing or late packages")
    check(not stats["pool_messages"] and not stats["over_budget_frames"] and not stats["device_excess_frames"] and
          not stats["demoted_frames"] and stats["project_textures"]["resident_peak_mib"] <= 240, "graphics budget")
    print(label, len(rows), "frames", phases["Combat"]["fps"], "battle", phases["Settlement"]["fps"], "settlement")
    return dict(path=str(root), warnings=warnings, choices=choices, seed=answer["Seed"],
                rounds=[dict(stage=int(i), won=bool(int(w)), corruption=int(c), impacts=int(a)) for i,w,c,a in records],
                orders=int(order[0][0]), merges=int(order[0][1]), held_s=float(seal[0][1]), flash_s=float(seal[0][2]),
                receipt_count=len(records), samples=len(rows), phases=phases, settlement_work=stats["settlement_work"],
                settlement_hooks=stats["engine_load"]["settlement"], texture_mib=stats["textures"]["resident_mib"],
                texture_ui_mib=round(stats["textures"]["ui_bytes"]/perf.MIB, 3), sampled=stats["project_textures"],
                over=stats["over_budget_frames"], demoted=stats["demoted_frames"], messages=stats["pool_messages"],
                inputs={f: hashlib.sha256((root/f).read_bytes()).hexdigest() for f in inputs})


def combine(results):
    """Recompute frame-weighted results from the original intervals, including hitches."""
    phases = ("Preparation", "Combat", "Settlement")
    buckets = {phase: [] for phase in phases}
    outcomes, slow, memory = [], [], []
    for name, route in results.items():
        root = Path(route["path"])
        files = sorted(f for f in route["inputs"] if f.startswith("RunFrames-"))
        runs = []
        for file in files:
            path = root / file
            check(hashlib.sha256(path.read_bytes()).hexdigest() == route["inputs"][file], "frame source changed")
            rows = list(perf.frame_rows(path))
            memory.extend(r["project_texture_bytes"] for r in rows)
            for (phase, stage), series in groupby(rows, key=lambda r: (r["phase"], r["stage"])):
                current = list(series)
                if phase not in buckets:
                    continue
                buckets[phase].extend(current)
                for row in current:
                    if row["ms"] > 60:
                        slow.append(dict(route=name, source=file, **{key: row[key] for key in
                            ("stage", "frame", "ms", "phase", "scene", "gc_duration_ms", "load_ms", "async_calls",
                             "sync_calls", "project_packages", "synchronous_packages")}))
                if phase == "Settlement":
                    runs.append(dict(route=name, stage=stage, first_frame=current[0]["frame"], **perf.timing(current)))
        check([run["stage"] for run in runs] == [r["stage"] for r in route["rounds"]], "settlement sequence")
        outcomes.extend(runs)
    totals = {name: perf.timing(rows) for name, rows in buckets.items()}
    check(len(memory) == sum(item["samples"] for item in results.values()), "incomplete frames")
    check(len(outcomes) == 29 and min(s["fps"] for s in outcomes) >= 45 and
          sum(s["frames"] for s in outcomes) == totals["Settlement"]["frames"] and
          not totals["Preparation"]["over_100"], "campaign budget")
    return dict(mode="timing", frames=len(memory), phases=totals, settlements=outcomes, slow=slow,
                projectPeakMiB=round(max(memory) / perf.MIB, 3),
                inputs={k: v["inputs"] for k, v in results.items()})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("Unity", "Story", "OriginFlower", "Retry"):
        parser.add_argument("--"+key, type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    parser.add_argument("--summary", type=Path, help="also pool raw frame intervals across the four sessions")
    opts = parser.parse_args()
    if opts.summary:
        check(opts.summary.resolve() != opts.report.resolve() and not opts.summary.exists(), "use a new summary")
    results = {key: audit(getattr(opts, key), key) for key in ("Unity", "Story", "OriginFlower", "Retry")}
    check(len({v["inputs"]["automation.log"] for v in results.values()}) == 4, "duplicate verification")
    summary = combine(results) if opts.summary else None
    with opts.report.open("x", encoding="utf8") as stream:
        json.dump(results, stream, indent=2, ensure_ascii=False)
        stream.write("\n")
    if opts.summary:
        with opts.summary.open("x", encoding="utf8") as stream:
            json.dump(summary, stream, indent=2, ensure_ascii=False)
            stream.write("\n")
