"""Read the native, hashed five-frame combat reviews. Counts include the actors and UI."""

import argparse
import collections
from hashlib import sha256
import json
import math
from pathlib import Path
import statistics

import cv2
import numpy as np

from release_evidence import read, require

SCENES = ("Shared", "Prism", "Ocean", "Forge", "Canvas", "Abyss", "Enrage", "Mirror")
METRICS = ("light", "pale", "vivid", "block")
SIDE = 552
METHOD = (
    "Peak pixel count per five-frame 552x552 region in the original 1920x1080 image. "
    "Includes characters, UI and ground. Vivid = OpenCV HSV S>=115 and V>=185, "
    "pale = all channels >=217, light = BT.601 grey >=185, block = largest "
    "8-connected light component. Aggregate changes compare sums of cue peaks. "
    "Not an isolated measure of shader energy or GPU cost."
)


def measure(screen, crop):
    left, top, right, bottom = crop
    require(screen is not None and screen.shape == (1080, 1920, 3), "Need the native HD readback")
    require(right-left == bottom-top == SIDE and 0 <= left < right <= 1920 and 0 <= top < bottom <= 1080,
            ("Invalid tracking region", crop))
    region = screen[top:bottom, left:right]
    hsv = cv2.cvtColor(region, cv2.COLOR_BGR2HSV)
    vivid = (hsv[:, :, 1] >= 115) & (hsv[:, :, 2] >= 185)
    pale = region.min(axis=-1) >= 217
    light = cv2.cvtColor(region, cv2.COLOR_BGR2GRAY) >= 185
    labels = cv2.connectedComponentsWithStats(np.uint8(light), connectivity=8)[2]
    return dict(light=int(light.sum()), pale=int(pale.sum()), vivid=int(vivid.sum()),
                block=int(labels[1:, cv2.CC_STAT_AREA].max(initial=0)))


def stats(group):
    require(len(group) > 0, "Empty comparison")
    result = {}
    for metric in METRICS:
        peaks = sorted(max(frame[metric] for frame in item["samples"]) for item in group)
        result[metric] = dict(sum=sum(peaks), median=float(statistics.median(peaks)),
                              p90=peaks[math.ceil(.9*len(peaks))-1], max=peaks[-1])
    return result


def collect(root):
    placement = read(Path(__file__).parent / "Presentation/CombatFX/Systems.json")
    entries = {}
    digests = {}
    tiers = collections.defaultdict(list)
    for scene in SCENES:
        source = root / scene
        exposures = source / "Details/exposures.json"
        series = read(exposures)
        sheets = read(source / "Sheets/frames.json")["samples"]
        require(series and set(series) == set(sheets), ("Mismatched sheets", scene))
        digests[scene] = sha256(exposures.read_bytes()).hexdigest()
        for key, item in series.items():
            require(key.startswith(scene+"_") and key not in entries, key)
            frames = item["samples"]
            require(set(frames) == {"01", "02", "03", "04", "05"} and len(sheets[key]) == 5, key)
            samples = []
            for index, stamp in enumerate(sorted(frames)):
                record = frames[stamp]
                other = sheets[key][index]
                name = f"{key}_{stamp}.png"
                require(record["file"] == other["file"] == name, ("Frame mismatch", name))
                raw = (source / name).read_bytes()
                require(record["sha256"] == other["sha256"] == sha256(raw).hexdigest(), ("Changed", name))
                image = cv2.imdecode(np.frombuffer(raw, np.uint8), cv2.IMREAD_COLOR)
                samples.append(measure(image, item["crop"]))
            cue = key.split("_", 1)[1].replace("_", ".")
            tier = placement.get(cue, {}).get("profile", "Miscellaneous")
            entries[key] = dict(cue=cue, tier=tier, roi=item["crop"], samples=samples)
            tiers[tier].append(entries[key])
        print(scene, len(entries), flush=True)
    require(len(entries) == 150, ("Incomplete combat cue suite", len(entries)))
    return dict(metric=METHOD, captures=len(entries)*5, all=stats(entries.values()),
                tiers={tier: stats(rows) for tier, rows in sorted(tiers.items())},
                exposure_sha256=digests, events=entries)


def compare(before, after):
    require(before["metric"] == after["metric"] == METHOD, "Different definitions")
    require(set(before["events"]) == set(after["events"]), "Different cue sets")
    changes = {}
    for metric in METRICS:
        old, new = (report["all"][metric]["sum"] for report in (before, after))
        changes[metric] = dict(before=old, after=new, percent=round(100*(new/old-1), 2) if old else None)
    return changes


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="CombatFX pass containing eight scenes")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--baseline", type=Path, help="Earlier result JSON from this tool")
    args = parser.parse_args()
    require(not args.output.exists(), "Use a new output to preserve the original")
    cv2.setNumThreads(1)
    result = collect(args.folder)
    if args.baseline:
        result["change"] = compare(read(args.baseline), result)
        result["baseline_sha256"] = sha256(args.baseline.read_bytes()).hexdigest()
    with args.output.open("x", encoding="utf8") as handle:
        json.dump(result, handle, indent=1)
        handle.write("\n")
    print(result.get("change", result["all"]))
