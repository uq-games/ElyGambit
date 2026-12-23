"""Negative controls for the release metrics. All input here is synthetic, never a release receipt."""
import contextlib
import csv
import io
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from profile_release import MIB, summarize, timing


class ReleaseMetrics(unittest.TestCase):
    def setUp(self):
        folder = TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.rows = [
            dict(frame=n, utc_ticks=n*166667, time=n/60, ms=16.67, stage=1, phase=phase, scene="Board",
                 width=1920, height=1080, drag=0, paused=0, load_ms=0., requests=0, paths=0, prepared=0,
                 streaming=1, over_bytes=0, pool_bytes=1000*MIB, rhi_texture_bytes=1600*MIB, used_local=3000*MIB,
                 budget_local=4800*MIB, demoted=0, ram=6700*MIB, virtual=11000*MIB, impacts=0, stats=1,
                 required=30*MIB, streamed_bytes=260*MIB, streamable_full=480*MIB, streamable_count=1024,
                 margin=5*MIB, reserve=60*MIB, capacity=1000*MIB, memory_sample=n,
                 project_texture_count=1211, project_texture_bytes=220*MIB, gc_duration_ms=0.,
                 async_calls=0, sync_calls=0, project_packages=0, synchronous_packages=0)
            for n, phase in enumerate(("Inactive", "Preparation", "Preparation", "Combat", "Settlement"), 1)
        ]
        self.rows[0].update(scene="Menu", load_ms=4., async_calls=1, project_packages=1)
        self.rows[1]["drag"] = 1
        self.rows[2]["load_ms"] = 2.5
        self.root.joinpath("Textures.csv").write_text(
            f"path,format,resident_bytes\n/Game/Assets/UI/Test.Test,BC7,{44*MIB}\n", "utf8")
        self.root.joinpath("automation.log").write_text("Test input\n", "utf8")

    def summary(self, mode="timing"):
        with (self.root/"RunFrames-Test.csv").open("w", newline="", encoding="utf8") as out:
            writer = csv.DictWriter(out, fieldnames=self.rows[0].keys())
            writer.writeheader()
            writer.writerows(self.rows)
        with contextlib.redirect_stdout(io.StringIO()):
            return summarize(self.root, mode)

    def test_limit_and_violations(self):
        self.assertEqual([], self.summary()["failed_checks"])
        for n, field, value, violation in (
            (0, "load_ms", 4.001, "scheduling"),
            (2, "load_ms", 2.501, "scheduling"),
            (1, "prepared", 1, "scheduling"),
            (1, "requests", 1, "scheduling"),
            (2, "ms", 100.01, "preparation over 100 ms"),
            (3, "over_bytes", 1, "graphics memory"),
            (3, "demoted", 1, "graphics memory"),
            (2, "budget_local", 0, "missing graphics measurements"),
            (4, "used_local", 0, "missing graphics measurements"),
            (3, "streaming", 0, "graphics memory"),
            (3, "project_texture_bytes", 240*MIB+1, "project texture peak"),
            (3, "frame", 7, "non-contiguous world recording"),
            (3, "width", 1366, "resolution"),
            (4, "load_ms", .001, "settlement load"),
            (4, "prepared", 1, "settlement load"),
            (4, "paths", 1, "incomplete preload trace"),
            (4, "paths", 1, "settlement load"),
            (4, "sync_calls", 1, "settlement project packages"),
            (4, "async_calls", 1, "settlement project packages"),
            (4, "project_packages", 1, "settlement project packages"),
            (4, "synchronous_packages", 1, "settlement project packages"),
            (4, "project_packages", -1, "missing engine load evidence"),
            (0, "project_packages", 0, "empty package probe"),
            (4, "ms", 22.223, "settlement timing"),
        ):
            with self.subTest(field=field, index=n):
                before = self.rows[n][field]
                self.rows[n][field] = value
                self.assertIn(violation, self.summary()["failed_checks"])
                self.rows[n][field] = before

    def test_each_round_and_maximum_frame(self):
        for i in range(6, 24):
            self.rows.append(dict(self.rows[4], frame=i, utc_ticks=166667*i))
        self.rows[-1]["ms"] = 60.
        result = self.summary()
        self.assertGreater(result["phases"]["Settlement"]["fps"], 45)
        self.assertIn("settlement timing", result["failed_checks"])
        self.rows[-1]["ms"] = 59.999
        self.assertNotIn("settlement timing", self.summary()["failed_checks"])
        self.rows[-1].update(stage=2, ms=23.)
        self.assertEqual([2], self.summary()["settlement_slow_stages"])
        for r in self.rows:
            r.update(project_packages=-1, synchronous_packages=-1)
        self.assertIn("missing engine load evidence", self.summary()["failed_checks"])
        shipping = self.summary("standalone")
        self.assertNotIn("missing engine load evidence", shipping["failed_checks"])
        self.assertIsNone(shipping["engine_load"]["settlement"]["project_packages"])
        self.assertIn("settlement timing", shipping["failed_checks"])

    def test_missing_stats_require_a_separate_bound(self):
        for r in self.rows:
            r.update(stats=0, over_bytes=-1, required=-1)
        result = self.summary("standalone")
        self.assertIsNone(result["over_budget_frames"])
        self.assertEqual(0, result["streaming_stat_frames"])
        self.assertEqual(200, result["streaming_bound"]["worst_spare_mib"])
        self.assertEqual([], result["failed_checks"])
        self.rows[3]["capacity"] = 800*MIB-1
        self.assertIn("unverified streaming capacity", self.summary("standalone")["failed_checks"])
        self.rows[3]["capacity"] = -1
        self.assertIn("unverified streaming capacity", self.summary("standalone")["failed_checks"])

    def test_budget_before_rounding(self):
        self.root.joinpath("Textures.csv").write_text(
            f"path,format,resident_bytes\n/Game/Assets/UI/Test.Test,BC7,{60*MIB+1}\n", "utf8")
        self.assertIn("resident textures", self.summary()["failed_checks"])
        self.root.joinpath("automation.log").unlink()
        self.assertIn("missing load log", self.summary()["failed_checks"])

    def test_keep_paused_hitch_and_expensive_tail(self):
        self.rows[2].update(ms=142.54, paused=1)
        stats = self.summary()
        self.assertIn("preparation over 100 ms", stats["failed_checks"])
        self.assertEqual(142.54, stats["phases"]["Preparation"]["max_ms"])
        series = [self.rows[0]] * 98 + [self.rows[2]] * 2
        self.assertEqual(142.54, timing(series)["p99_ms"])


if __name__ == "__main__":
    unittest.main()
