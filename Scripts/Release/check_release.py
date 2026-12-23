"""Check actual UAT milestones, staged files, and extracted player archives. No engine invocation."""
from __future__ import annotations

import argparse
from hashlib import sha256
import json
from pathlib import Path, PurePosixPath
import re
import zipfile

ROOT = Path(__file__).resolve().parents[2]
FORBIDDEN = {".pdb", ".map", ".log", ".dmp", ".udebugsymbols", ".exp", ".lib", ".pem", ".key", ".pfx"}
CONTENT = Path("ElyGambit/Content")


def require(ok, message):
    if not ok:
        raise ValueError(message)


def digest(path):
    h = sha256()
    with path.open("rb") as fp:
        for block in iter(lambda: fp.read(2**20), b""):
            h.update(block)
    return h.hexdigest()


def check_log(text: str):
    steps = []
    for name in ("BUILD", "COOK", "STAGE", "PACKAGE", "ARCHIVE"):
        for marker in ("STARTED", "COMPLETED"):
            match = re.search(r"\*{3,}\s*" + name + r" COMMAND " + marker + r"\s*\*{3,}", text)
            require(match is not None, f"missing {name} {marker}")
            require(not steps or steps[-1][1] < match.start(), f"out of sequence {name} {marker}")
            steps.append((name + "_" + marker, match.start()))
    block = text[steps[2][1]:steps[3][1]]
    results = re.findall(r"Success - (\d+) error\(s\), (\d+) warning\(s\)", block)
    require(len(results) == 1 and int(results[0][0]) == 0, ("unexpected Cook result", results))
    errors = re.findall(r"(?im)^.*(?:\bError:|Fatal error:|Ensure condition failed|Cook failed|BUILD FAILED).*$", text)
    require(not errors, ("UAT diagnostics", errors[:10]))
    require(re.search(r"\bBUILD SUCCESSFUL\b", text[steps[-1][1]:]), "missing UAT completion")
    warnings = [line.strip() for line in block.splitlines() if ": Warning:" in line]
    return dict(steps=[s[0] for s in steps], cookErrors=0, cookWarnings=int(results[0][1]),
                warningLogLines=warnings)


def check_staged(player: Path):
    require((player / "ElyGambit.exe").is_file(), "Missing player launcher")
    game = player / "ElyGambit/Binaries/Win64/ElyGambit-Win64-Shipping.exe"
    require(game.is_file() and game.stat().st_size > 1_000_000, "Missing Shipping image")
    files = {}
    for name in ("ThirdPartyNotices/Fonts", "ThirdPartyNotices/BossWall",
                 "ThirdPartyNotices/Endings20261110", "Movies/Elysia"):
        folder = ROOT / "Content" / name
        require(folder.is_dir(), ("missing source", folder))
        for source in sorted(folder.rglob("*")):
            if not source.is_file():
                continue
            rel = CONTENT / source.relative_to(ROOT / "Content")
            target = player / rel
            require(target.is_file() and source.stat().st_size and digest(target) == digest(source),
                    ("staged non-UFS input differs", str(rel)))
            files[rel.as_posix()] = digest(target)
    require((CONTENT / "ThirdPartyNotices/Fonts/OFL-BarlowCondensed.txt").as_posix() in files,
            "missing combat typeface attribution")
    require(sum(path.endswith(".mp4") for path in files) == 3, "three movie files required")
    return {"launcher": digest(player / "ElyGambit.exe"), "shipping": digest(game), "loose": files}


def parse_manifest(text):
    expected = {}
    for line in text.splitlines():
        key, sep, name = line.partition("  ")
        require(re.fullmatch("[0-9a-f]{64}", key) and sep and name and "\\" not in name and ":" not in name and
                ".." not in PurePosixPath(name).parts and not name.startswith("/") and
                PurePosixPath(name).as_posix() == name, ("bad manifest row", line))
        require(name.casefold() != "sha256sums.txt", "manifest cannot list itself")
        for part in PurePosixPath(name).parts:
            require(part == part.rstrip(". ") and not re.fullmatch(r"(?:con|nul|prn|aux|com[1-9]|lpt[1-9])(?:[.].*)?",
                                                                    part, re.IGNORECASE),
                    ("invalid Windows filename", part))
        require(name not in expected, ("duplicate row", name))
        expected[name] = key
    require("ElyGambit.exe" in expected and "RELEASE-METADATA.json" in expected, "incomplete manifest")
    return expected


def check_zip(path, expanded):
    zipped = digest(path)
    checksum = path.with_name(path.name + ".sha256").read_text("ascii").strip()
    require(checksum == f"{zipped}  {path.name}", "ZIP checksum differs")
    with zipfile.ZipFile(path) as arc:
        files = arc.namelist()
        require(len(set(entry.casefold() for entry in files)) == len(files), "duplicate ZIP names")
        manifest = arc.read("SHA256SUMS.txt")
        names = parse_manifest(manifest.decode("utf8"))
        names["SHA256SUMS.txt"] = sha256(manifest).hexdigest()
        require(set(files) == set(names), "unlisted or missing entries")
        for name in files:
            rel = PurePosixPath(name)
            require(rel.suffix.lower() not in FORBIDDEN and
                    not {"saved", "intermediate", ".git"} & {p.lower() for p in rel.parts},
                    ("developer file in ZIP", name))
        if expanded:
            require(not expanded.exists(), "use a new directory for extraction")
            expanded.mkdir(parents=True)
            arc.extractall(expanded)
        else:
            for name in files:
                h = sha256()
                with arc.open(name) as stream:
                    for block in iter(lambda: stream.read(2**20), b""):
                        h.update(block)
                require(h.hexdigest() == names[name], ("archive checksum differs", name))
    result = dict(archive=path.name, bytes=path.stat().st_size, sha256=zipped, entries=len(names))
    if expanded:
        got = {f.relative_to(expanded).as_posix(): f for f in expanded.rglob("*") if f.is_file()}
        require(got.keys() == names.keys(), "unpacked tree differs")
        for name, item in got.items():
            require(digest(item) == names[name], ("unpacked checksum differs", name))
        result["extracted"] = str(expanded.resolve())
        result["extractedBytes"] = sum(f.stat().st_size for f in got.values())
        result["player"] = check_staged(expanded)
    return result


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    kind = ap.add_mutually_exclusive_group(required=True)
    kind.add_argument("--log", type=Path)
    kind.add_argument("--player", type=Path)
    kind.add_argument("--zip", type=Path)
    ap.add_argument("--extract", type=Path)
    ap.add_argument("--report", type=Path)
    args = ap.parse_args()
    require(not args.report or not args.report.exists(), "use a new receipt")
    if args.log:
        result = check_log(args.log.read_text("utf-8-sig", errors="replace"))
        result["sha256"] = digest(args.log)
    elif args.player:
        result = check_staged(args.player)
    else:
        result = check_zip(args.zip, args.extract)
    if args.report:
        with args.report.open("x", encoding="utf8") as file:
            json.dump(result, file, indent=2, ensure_ascii=False)
            file.write("\n")
    print(json.dumps({k: v for k, v in result.items() if k not in ("loose", "player", "warningLogLines")}))


if __name__ == "__main__":
    main()
