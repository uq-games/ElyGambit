"""Verify a fresh Win64 Shipping playthrough. Consume real game frames, never issue input."""
from __future__ import annotations

import argparse
from hashlib import sha256
import itertools
import json
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Build"))
import profile_release as perf  # noqa: E402


def require(condition, why):
    if not condition:
        raise ValueError(why)


def seconds(start, end):
    require(end >= start, "clock reversal")
    return round((end - start) / 10_000_000, 6)


def check_launch(record):
    require(record["version"] == 1 and record["scenario"] == "Campaign" and record["fresh"] is True,
            "cold run requires a fresh user profile")
    require(record["gameExitCode"] == record["launcherExitCode"] == 0, "player didn't exit successfully")
    require(record["requestUtcTicks"] > 0 and record["requestUtcTicks"] <= record["launcherStartUtcTicks"]
            <= record["gameStartUtcTicks"] < record["gameEndUtcTicks"], "inconsistent process clocks")
    require(record["gamePid"] > 0 and record["launcherPid"] > 0 and record["gamePid"] != record["launcherPid"],
            "process identity")
    user_arg = '-UserDir="' + record["userDir"].replace("\\", "/") + '"'
    require(record["arguments"] == ["-EGMeasure", user_arg, "-windowed", "-ResX=1920", "-ResY=1080",
                                    "-ForceRes", "-d3d12"], "unexpected process arguments")
    require(Path(record["launcher"]).name == "ElyGambit.exe" and
            Path(record["game"]).name == "ElyGambit-Win64-Shipping.exe", "unexpected executable")
    for name in ("game", "launcher"):
        require(re.fullmatch("[0-9a-f]{64}", record[name+"Sha256"]), "incomplete binary identity")


def campaign(record, rows):
    check_launch(record)
    require(rows and record["gameStartUtcTicks"] <= rows[0]["utc_ticks"] <=
            rows[-1]["utc_ticks"] <= record["gameEndUtcTicks"], "recording outside player lifetime")
    require(all(r["scene"] != "Failed" for r in rows), "failed scene transition")
    require(all((r["providers"], r["baseline_verified"], r["revision"]) == (1, 1, 0) for r in rows),
            "expected one verified Ed25519 revision zero provider throughout")
    require(all(r["width"] == 1920 and r["height"] == 1080 for r in rows), "resolution changed")
    require(all(r["ms"] >= 0 for r in rows), "negative duration")
    require(all(r["used_local"] > 0 and r["budget_local"] > 0 and r["ram"] > 0 for r in rows),
            "missing hardware measurements")
    require(all(r.get("gpu_source") in (1, 2) and r.get("gpu_vendor", 0) > 0 and
                r.get("gpu_device", 0) > 0 for r in rows) and
            len({(r["gpu_vendor"], r["gpu_device"]) for r in rows}) == 1, "missing or mixed video adapter")
    require(any(r["drag"] for r in rows), "missing deployment input")
    stamps = {}

    def reach(event, after=-1, **match):
        for i in range(after+1, len(rows)):
            if all(rows[i][k] == v for k, v in match.items()):
                stamps[event] = rows[i]["utc_ticks"]
                return i
        raise ValueError("missing or out of order " + event)

    menu = reach("menu", scene="Menu", phase="Inactive")
    opening = reach("start", menu, scene="Opening", stage=1)
    first_board = reach("board", opening, stage=1, scene="Board", phase="Preparation", receipts=0)
    pos = first_board
    for stage in range(1, 8):
        if stage != 1:
            pos = reach(f"prepare{stage}", pos, stage=stage, scene="Board", phase="Preparation", receipts=stage-1)
        pos = reach(f"battle{stage}", pos, stage=stage, phase="Combat", receipts=stage-1)
        pos = reach(f"settle{stage}", pos, stage=stage, phase="Settlement", scene="Showdown", receipts=stage-1)
        if stage in (2, 4, 6):
            pos = reach(f"reward{stage}", pos, stage=stage, phase="Reward", receipts=stage)
    require(not any(r["scene"] == "Finale" for r in rows), "postgame cinematic intercepted result")
    won = reach("result", pos, stage=7, phase="Finished", scene="Board", receipts=7, last_win=1)
    require(all((r["phase"], r["scene"], r["stage"], r["receipts"]) == ("Settlement", "Showdown", 7, 6)
                for r in rows[pos:won]), "last settlement did not go directly to result")
    stamps["last_showdown_frame"] = rows[won-1]["utc_ticks"]
    reach("return", won, scene="Menu", phase="Inactive", receipts=0)
    phase_sequence = [(phase, stage) for (phase, stage), _ in
                      itertools.groupby(rows, key=lambda r: (r["phase"], r["stage"]))
                      if phase in ("Combat", "Settlement")]
    require(phase_sequence == [(phase, stage) for stage in range(1, 8)
                               for phase in ("Combat", "Settlement")], "extra or incomplete battles")
    matches = [r for r, _ in itertools.groupby(rows[:won+1], key=lambda x: x["receipts"])]
    require(matches == list(range(8)), "non-monotonic or incomplete round receipts")
    for n, group in itertools.groupby(rows[:won+1], key=lambda r: r["receipts"]):
        if n:
            outcomes = {r["last_win"] for r in group}
            require(len(outcomes) == 1 and outcomes <= {0, 1}, f"changed outcome for receipt {n}")
    times = {
        "request_to_menu": seconds(record["requestUtcTicks"], stamps["menu"]),
        "launcher_to_menu": seconds(record["launcherStartUtcTicks"], stamps["menu"]),
        "game_to_menu": seconds(record["gameStartUtcTicks"], stamps["menu"]),
        "menu_interaction": seconds(stamps["menu"], stamps["start"]),
        "opening_to_board": seconds(stamps["start"], stamps["board"]),
        "request_to_board_including_menu": seconds(record["requestUtcTicks"], stamps["board"]),
        "last_showdown_frame_to_result": seconds(stamps["last_showdown_frame"], stamps["result"]),
        "board_to_result": seconds(stamps["board"], stamps["result"]),
    }
    return dict(clocks_seconds=times, event_ticks=stamps, receipt_sequence=matches,
                results=[r["last_win"] for _, it in itertools.groupby(rows[:won+1], key=lambda x: x["receipts"])
                         if (r := next(it))["receipts"] > 0],
                verified_revision=0, providers=1, returned_to_menu=True,
                first_battle=perf.timing([r for r in rows if r["stage"] == 1 and r["phase"] == "Combat"]),
                first_settlement=perf.timing([r for r in rows if r["stage"] == 1 and r["phase"] == "Settlement"]))


def evaluate(folder):
    record = json.loads((folder / "launch.json").read_text("utf-8-sig"))
    check_launch(record)
    profile = folder / "Profile"
    require(Path(record["userDir"]).name == profile.name, "profile mismatch")
    require(not list(profile.rglob("*.dmp")) and not list(profile.rglob("CrashContext.runtime-xml")),
            "crash artifacts in isolated profile")
    paths = sorted(profile.rglob("RunFrames-*.csv"), key=lambda path: path.name)
    require(paths and len({p.parent for p in paths}) == 1, "missing or mixed recording folders")
    rows, sources = [], {}
    for p in paths:
        require(re.fullmatch(r"RunFrames-" + str(record["gamePid"]) + r"-[0-9]+\.csv", p.name),
                f"foreign recording {p}")
        seq = list(perf.frame_rows(p))
        require(seq and seq[0]["ms"] == 0 and all(r["ms"] > 0 for r in seq[1:]), f"invalid samples in {p}")
        require(all(a["frame"] + 1 == b["frame"] and a["utc_ticks"] <= b["utc_ticks"]
                    for a, b in zip(seq, seq[1:])), f"gaps in {p}")
        rows.extend(seq)
        sources[p.relative_to(folder).as_posix()] = sha256(p.read_bytes()).hexdigest()
    rows.sort(key=lambda r: r["utc_ticks"])
    stats = perf.summarize(paths[0].parent, "standalone")
    result = campaign(record, rows)
    result.update(launch=record, sources=sources, profile=stats,
                  scope="Fresh game processes and player profile. OS file and driver cache state uncontrolled. "
                        "UTC scene boundaries and game-thread intervals, not presentation or GPU timings. "
                        "Null over_budget_frames means engine STATS unavailable. See streaming_bound for 0.5s samples.")
    (folder / "player.json").write_text(json.dumps(result, ensure_ascii=False, indent=2)+"\n", encoding="utf8")
    require(stats["samples"] == len(rows) and not stats["failed_checks"], stats["failed_checks"])
    print("Verified 7 battles, rewards, direct result, menu return and normal exit.")
    print(json.dumps(result["clocks_seconds"]))
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    evaluate(parser.parse_args().folder.resolve())
