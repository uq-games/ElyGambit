"""Check the authored rows, optionally against a fresh editor GetProperties export."""
import argparse
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def require(equal, label):
    if not equal:
        raise ValueError(label)


def compare(actual, expected, path):
    if isinstance(expected, dict):
        for key, value in expected.items():
            item = actual.get(key, actual.get(key[0].lower() + key[1:]))
            compare(item, value, path + "." + key)
    else:
        require(actual == expected, f"{path} differs from the approved copy")


def check(readback=None):
    doc = (ROOT / "Docs/UE59_PlayerFacingCopy.md").read_text(encoding="utf-8-sig")
    catalog = read_json(ROOT / "Scripts/Build/Campaign/Catalog.json")
    expected = {}
    for name, block in re.findall(r"^### \d+.*?\x60(DA_Hero_\w+)\x60）\n((?:- .+\n){5})", doc, re.M):
        lines = block.splitlines()
        roles = json.loads(lines[0].split(chr(96))[1])
        info = {"RoleLabels": roles, "Summary": lines[1].split("：", 1)[1].replace("**", "")}
        for key, line in zip(("Attack", "Passive", "Ultimate"), lines[2:]):
            title, description = line.split("：", 1)
            info[key] = {"Title": title.split(" · ")[1].strip("*"), "Description": description.replace("**", "")}
        expected["Heroes/" + name] = {"Info": info}
    require(len(expected) == 12, "Expected 12 playable heroes")
    for line in doc.splitlines():
        if line.startswith("| " + chr(96) + "DA_"):
            name, display, category, description = [
                cell.strip().strip(chr(96)).replace("**", "") for cell in line.split("|")[1:5]
            ]
            expected["Stigmata/" + name] = {
                "DisplayName": display, "Category": category, "RichDescription": description
            }
    require(len(expected) == 32, "Expected 20 signets and routes")
    for key, fields in expected.items():
        name = key.split("/")[1]
        row = catalog[key]["fields"]
        compare(row, fields, key)
        if "Info" in fields:
            portrait = row["PresentationProfile"]["portrait"]
            require(portrait["refPath"].endswith(".T_Portrait_Clean_" + name[8:]), name + " portrait")
            fields["PresentationProfile"] = {"portrait": portrait}
        if readback is not None:
            compare(readback[name], fields, name)
    print("Matched 12 heroes, 36 skills, 20 rewards and 12 portrait references" +
          (" including editor readback." if readback is not None else " in Catalog.json."))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--readback", type=Path)
    source = parser.parse_args().readback
    check(read_json(source) if source else None)
