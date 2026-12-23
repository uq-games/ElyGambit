"""Offline checks for the UE 5.9 build receipts. These tests do not run a Cook."""
from __future__ import annotations

from hashlib import sha256
from pathlib import Path
import tempfile
import unittest
import zipfile

import check_release as proof
import runtime_assets as runtime
import review_runs


def run_log():
    lines = []
    for name in ("BUILD", "COOK", "STAGE", "PACKAGE", "ARCHIVE"):
        lines.append(f"********** {name} COMMAND STARTED **********")
        if name == "COOK":
            lines.append("LogInit: Display: Success - 0 error(s), 2 warning(s)")
        lines.append(f"********** {name} COMMAND COMPLETED **********")
    return "\n".join([*lines, "BUILD SUCCESSFUL"])


class BuildReceipts(unittest.TestCase):
    def test_overflow(self):
        log = "OVERFLOW_UI=checked gap=52.5 y=865.0..894.0 cards=905.0"
        self.assertEqual(review_runs.check_overflow(log)["bottom"], 894)
        for text in ("", log + "\n" + log, log.replace("52.5", "11.9"),
                     log.replace("905.0", "890.0"), log.replace("894.0", "849.0")):
            with self.subTest(text=text), self.assertRaises(ValueError):
                review_runs.check_overflow(text)

    def test_cook(self):
        result = proof.check_log(run_log())
        self.assertEqual((0, 2), (result["cookErrors"], result["cookWarnings"]))
        self.assertEqual(10, len(result["steps"]))

    def test_failures(self):
        for before, after in [("0 error", "1 error"), ("Success - ", ""), ("STAGE COMMAND", "OMITTED"),
                              ("COOK COMMAND COMPLETED", "COOK COMMAND STARTED"), ("BUILD SUCCESSFUL", ""),
                              ("BUILD SUCCESSFUL", "LogCook: Error: bad input\nBUILD SUCCESSFUL"),
                              ("BUILD SUCCESSFUL", "Ensure condition failed: example\nBUILD SUCCESSFUL")]:
            with self.subTest(after=after), self.assertRaises(ValueError):
                proof.check_log(run_log().replace(before, after))

    def test_source(self):
        entries = runtime.generate()
        n = runtime.validate(runtime.load(runtime.MANIFEST), entries)
        self.assertGreater(n, 2000)
        domain = {row["package"].split("/")[-1] for row in entries["assets"]
                  if "star sea surface" in row["reason"] or row["package"].endswith("/M_EG_StarSea")}
        self.assertEqual(domain, {"M_EG_StarSea", "T_C2_StarSea_Cloud", "T_C2_StarSea_Star", "T_C2_StarSea_Mask"})
        self.assertEqual(sum("GAS tag scan" in row["reason"] for row in entries["assets"]), 141)
        self.assertEqual(sum("data" in row["reason"].split(" + ") for row in entries["assets"]), 102)
        with self.assertRaises(ValueError):
            runtime.validate({**entries, "assets": entries["assets"][:-1]}, entries)
        with self.assertRaises(ValueError):
            list(runtime.packages({"refPath": "/Game/Blueprints/UI/Common/WBP_ActionButton.WBP_Other_C"}))

    def test_manifest(self):
        key = "a" * 64 + "  "
        valid = key + "ElyGambit.exe\n" + key + "RELEASE-METADATA.json\n"
        self.assertEqual(2, len(proof.parse_manifest(valid)))
        for bad in ("../file", "/file", "ElyGambit.exe", "C:/file", "hidden//a", "a\\b",
                    "folder/../ElyGambit.exe", "SHA256SUMS.txt", "hidden. /a", "aux.txt"):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                proof.parse_manifest(valid + key + bad)

    @staticmethod
    def sample(path, more=None, wrong=False):
        files = {"ElyGambit.exe": b"sample", "RELEASE-METADATA.json": b"{}",
                 "运行说明.txt": b"sample document", **(more or {})}
        with zipfile.ZipFile(path, "w") as arc:
            sums = []
            for name, data in files.items():
                arc.writestr(name, data)
                sums.append(f"{sha256(data).hexdigest()}  {name}")
            manifest = "\n".join(sums)
            if wrong:
                manifest = "b" * 64 + manifest[64:]
            arc.writestr("SHA256SUMS.txt", manifest)
        path.with_name(path.name + ".sha256").write_text(f"{proof.digest(path)}  {path.name}\n", "ascii")

    def test_zip_stream(self):
        with tempfile.TemporaryDirectory() as name:
            path = Path(name) / "z.zip"
            self.sample(path)
            self.assertEqual(4, proof.check_zip(path, None)["entries"])
            with self.assertRaises(ValueError):
                proof.check_zip(path, path.parent)
            path.write_bytes(path.read_bytes() + b"changed")
            with self.assertRaises(ValueError):
                proof.check_zip(path, None)
            self.sample(path, wrong=True)
            with self.assertRaises(ValueError):
                proof.check_zip(path, None)

    def test_exclusions(self):
        with tempfile.TemporaryDirectory() as name:
            path = Path(name) / "z.zip"
            for item in ("a.pdb", "private.pem", "Saved/Config/file.ini", "b/.git/object", "elygambit.exe"):
                self.sample(path, {item: b"x"})
                with self.subTest(name=item), self.assertRaises(ValueError):
                    proof.check_zip(path, None)


if __name__ == "__main__":
    unittest.main()
