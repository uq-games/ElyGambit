"""Synthetic, in-memory contract tests only. No test frames are written as player evidence."""
from copy import deepcopy
import unittest

import measure_player as verify


class Playthrough(unittest.TestCase):
    def setUp(self):
        self.record = dict(version=1, scenario="Campaign", userDir="Profile", fresh=True, launcher="ElyGambit.exe",
                           game="ElyGambit-Win64-Shipping.exe", launcherPid=100, gamePid=101,
                           launcherSha256="b"*64, gameSha256="d"*64, launcherExitCode=0, gameExitCode=0,
                           requestUtcTicks=1000, launcherStartUtcTicks=2000, gameStartUtcTicks=5000,
                           gameEndUtcTicks=100_000_000,
                           arguments=["-EGMeasure", '-UserDir="Profile"', "-windowed", "-ResX=1920", "-ResY=1080",
                                      "-ForceRes", "-d3d12"])
        self.rows = []

        def add(phase, scene, stage, n):
            self.rows.append(dict(phase=phase, scene=scene, stage=stage, receipts=n, last_win=1 if n else -1,
                                  providers=1, baseline_verified=1, revision=0, width=1920, height=1080, ms=20.0,
                                  drag=int(phase == "Preparation"), used_local=1, budget_local=2, ram=2,
                                  gpu_source=2, gpu_vendor=4318, gpu_device=12000,
                                  utc_ticks=8_001_000 + 200_000*len(self.rows), requests=0, paths=0, prepared=0,
                                  load_ms=0.0))

        add("Inactive", "Menu", 0, 0)
        add("Loading", "Opening", 1, 0)
        for stage in range(1, 8):
            add("Preparation", "Board", stage, stage-1)
            add("Combat", "Board", stage, stage-1)
            add("Settlement", "Showdown", stage, stage-1)
            if stage in (2, 4, 6):
                add("Reward", "Board", stage, stage)
        add("Finished", "Board", 7, 7)
        add("Inactive", "Menu", 0, 0)

    def test_clock_and_counts(self):
        result = verify.campaign(self.record, self.rows)
        self.assertEqual(result["clocks_seconds"]["request_to_menu"], 0.8)
        self.assertEqual(result["clocks_seconds"]["opening_to_board"], 0.02)
        self.assertEqual(result["first_settlement"]["fps"], 50)
        self.assertEqual(result["receipt_sequence"], list(range(8)))
        self.assertEqual(result["results"], [1]*7)

    def test_direct_result_no_movie_or_intermediate_screen(self):
        for scene in ("Finale", "Loading", "Transformation", "Opening"):
            with self.subTest(scene=scene), self.assertRaises(ValueError):
                extra = dict(self.rows[-2], scene=scene)
                verify.campaign(self.record, self.rows[:-2] + [extra] + self.rows[-2:])

    def test_boot_rejected(self):
        for k, v in [("launcherExitCode", 1), ("gameExitCode", -1), ("gamePid", 100), ("fresh", False),
                     ("gameStartUtcTicks", 90_000_000), ("arguments", ["-EGMeasure", "-NoSound"]),
                     ("game", "UnrealEditor.exe"), ("gameSha256", "bad")]:
            with self.subTest(k=k), self.assertRaises(ValueError):
                verify.campaign(dict(self.record, **{k: v}), self.rows)

    def test_malformed_rows(self):
        for i, field, value in [(0, "providers", 2), (3, "baseline_verified", 0), (5, "revision", 1),
                                (9, "height", 720), (4, "scene", "Failed"), (6, "stage", 3),
                                (0, "ms", -1), (-2, "receipts", 5), (-3, "last_win", 0), (-2, "last_win", 0)]:
            with self.subTest(field=field), self.assertRaises(ValueError):
                rows = deepcopy(self.rows)
                rows[i][field] = value
                verify.campaign(self.record, rows)

    def test_one_bad_gpu_sample_invalidates_the_run(self):
        for field, bad in (("used_local", 0), ("budget_local", 0), ("ram", 0), ("gpu_vendor", 0),
                           ("gpu_source", 0), ("gpu_device", 12345)):
            with self.subTest(field=field), self.assertRaises(ValueError):
                rows = deepcopy(self.rows)
                rows[4][field] = bad
                verify.campaign(self.record, rows)

    def test_every_checkpoint(self):
        for i in range(len(self.rows)):
            with self.subTest(removed=i), self.assertRaises(ValueError):
                verify.campaign(self.record, self.rows[:i] + self.rows[i+1:])


if __name__ == "__main__":
    unittest.main()
