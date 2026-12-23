"""Re-check historical pass receipts without depending on the current revision of a .uasset."""
from argparse import ArgumentParser
from collections import Counter
from hashlib import sha256
from pathlib import Path
import json
import re

from PIL import Image


def require(ok, reason):
    if not ok:
        raise ValueError(str(reason))


def digest(path):
    with path.open("rb") as stream:
        value = sha256()
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            value.update(chunk)
    return value.hexdigest()


def read(path):
    return json.loads(path.read_text("utf-8-sig"))


def validate_hash(base, name, expected):
    path = (base/name).resolve()
    require(path.is_relative_to(base) and path.is_file() and digest(path) == expected, path)
    return path


def gate(path):
    data = read(path)
    require(data["architecture_zero"] == 27 and data["automation_passed"] >= 108, path)
    require(set(data["development_targets"]) == {"ElyGambitEditor","ElyGambit"}, path)
    require(data["campaign_mcp_verified"] >= 102 and data["cue_mcp_verified"] >= 135, path)
    records = data["receipt_sha256"]
    require(len(records) >= 6, "Missing receipts in " + str(path))
    for name, checksum in records.items():
        validate_hash(path.parent, name, checksum)
    tests = read(path.parent/data["checks"]/"Automation/index.json")
    require(tests["succeeded"] == data["automation_passed"] == len(tests["tests"]) and
            all(t["state"]=="Success" for t in tests["tests"]), path)
    result = {key: data[key] for key in ("automation_passed","campaign_mcp_verified","cue_mcp_verified")}
    result["proofs"] = len(records)
    result["gate_sha256"] = digest(path)
    snapshot = path.with_name("Snapshot.json")
    if snapshot.is_file():
        saved = read(snapshot)
        validate_hash(path.parent, "Snapshot.zip", saved["archive"])
        result["archived_files"] = len(saved["files"])
    return result


def inspect(folder):
    folder = folder.resolve()
    def files(pattern):
        return sorted(p for p in folder.rglob(pattern)
                      if not any(part.startswith("Rejected") for part in p.relative_to(folder).parts))
    gates = {path.relative_to(folder).as_posix():gate(path) for path in files("gate.json")}
    require("gate.json" in gates, "No primary gate in " + str(folder))
    shots = set()
    unique = set()
    counts = Counter()
    seen = {}
    for index in files("Sheets/frames.json"):
        source = index.parents[1]
        for name, frames in read(index)["samples"].items():
            require(4 <= len(frames) <= 6, (index, name, len(frames)))
            sheet = index.parent/(name + ".jpg")
            require(sheet.is_file() and sheet.resolve().is_relative_to(folder), sheet)
            require(name not in seen, ("Ambiguous series", name, index, seen.get(name)))
            seen[name] = index.as_posix()
            with Image.open(sheet) as image:
                image.verify()
            for sample in frames:
                path = validate_hash(source, sample["file"], sample["sha256"])
                require(path not in shots, ("Reused path",path))
                with Image.open(path) as image:
                    require(image.size == (1920,1080) and image.format == "PNG", path)
                    image.verify()
                shots.add(path)
                unique.add(sample["sha256"])
            counts[len(frames)] += 1
    require(counts, "No image sequences in " + str(folder))
    return dict(gates=gates, series=len(seen), series_by_length=dict(counts),
                exposures=len(shots), unique_images=len(unique))


def main():
    p=ArgumentParser()
    p.add_argument("root", type=Path)
    p.add_argument("passes", nargs="+", help="M1/Pass1 M1/Pass2 ...")
    p.add_argument("--output", type=Path)
    args=p.parse_args()
    rows={}
    for part in args.passes:
        require(re.fullmatch(r"M[1-5]/Pass[1-9]\d*",part) and part not in rows, part)
        r=rows[part]=inspect(args.root/part)
        print(part, r["series"], "series,", r["exposures"], "samples,", r["unique_images"], "distinct PNGs")
    print("Total samples", sum(item["exposures"] for item in rows.values()))
    if args.output:
        with args.output.open("x", encoding="utf8") as output:
            json.dump(rows, output, indent=2)
            output.write("\n")


if __name__ == "__main__":
    main()

