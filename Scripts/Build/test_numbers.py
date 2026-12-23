"""Verify the live HUD audit on controlled inputs, without any game assets."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from review_numbers import FIELDS, analyze, overlap, verify


class NumberReview(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        (self.folder / "automation.log").write_text(
            "EG campaign FX frame=Live7_Hero_Hua_Ultimate_03 age=0.28 stage=7 tick=51\n", encoding="utf8")

    def audit(self, rows):
        (self.folder / "NumberBounds.csv").write_text(
            ",".join(FIELDS) + "\n" + "\n".join(rows) + "\n", encoding="utf8")
        return analyze(self.folder)

    @staticmethod
    def sample(tick, dx=15, opacity=.5, reverse=False):
        rows = [(13, 90, 1), (35, 90+dx, opacity)]
        if reverse:
            rows.reverse()
        return [f"{tick},{i},{seed},20,2,{i},.3,{a},{x},200,10,15,1.04"
                for i, (seed, x, a) in enumerate(rows)]

    def test_outlines_and_containment(self):
        a = dict(x=100, y=100, half_x=50, half_y=20)
        inside = dict(x=105, y=110, half_x=10, half_y=5)
        self.assertEqual(overlap(a, inside), 1.)
        self.assertEqual(overlap(inside, a), 1.)
        self.assertEqual(overlap(a, dict(inside, y=125)), 0.)
        self.assertEqual(overlap(a, dict(inside, y=122.5)), .25)

    def test_pair_and_frame_timing(self):
        result = self.audit(self.sample(50) + self.sample(51, reverse=True) +
                            self.sample(52, opacity=.4999) + self.sample(55, dx=0) + self.sample(56, dx=19))
        self.assertEqual(result["frames"], 5)
        self.assertEqual(result["simultaneous"], 4)
        self.assertEqual(result["severe"], 3)
        self.assertEqual(result["critical"], 3)
        self.assertEqual(result["obscuredFrames"], 1)
        self.assertEqual(result["longestRun"], 2)
        self.assertEqual(result["severeRuns"], 2)
        self.assertEqual(result["mixedOpacityOverlaps"], 1)
        self.assertEqual(result["affectedShots"], ["Live7_Hero_Hua_Ultimate_03"])

    def test_gate_rejects_short_duplicate_or_blocked_captures(self):
        clear = dict(frames=600, simultaneous=100, shots=15, peak=6, duplicateIDs=0, severeFrames=0)
        verify(clear)
        for key, value in (("severeFrames", 1), ("duplicateIDs", 1), ("shots", 5), ("peak", 2),
                           ("frames", 90), ("simultaneous", 9)):
            with self.subTest(key=key), self.assertRaises(ValueError):
                verify({**clear, key: value})

    def test_missing_or_invalid_data(self):
        for rows in ([], self.sample(51, opacity="nan"), self.sample(51)[1:],
                     self.sample(51) + self.sample(50), ["51,0"], self.sample(51, opacity=2)):
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                self.audit(rows)
        (self.folder / "automation.log").write_text("", encoding="utf8")
        with self.assertRaisesRegex(ValueError, "live cue"):
            self.audit(self.sample(51))


if __name__ == "__main__":
    unittest.main()
