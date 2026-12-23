"""Adversarial recordings for the live damage source and motion audit."""
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from review_numbers import FIELDS
from review_sources import trace, verify


class SourceAudit(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.origins = self.folder / "NumberOrigins.csv"
        self.bounds = self.folder / "NumberBounds.csv"
        self.launches = ["frame,seed,subject,head_x,head_y,origin_x,origin_y"] + [
            f"1,{i},{i + 1:032x},100,200,103,220" for i in range(10)]
        self.origins.write_text("\n".join(self.launches)+"\n", encoding="utf8")

    def record(self, xs=(107, 107, 107, 107), ys=(210, 190, 175, 175), ages=(0, .1, .4, .9)):
        self.bounds.write_text(",".join(FIELDS)+"\n"+"\n".join(
            f"{tick},{i},{i},21,1,0,{t},1,{x},{y},10,10,1" for tick, (x, y, t) in
            enumerate(zip(xs, ys, ages), 1) for i in range(10))+"\n", encoding="utf8")
        return trace(self.folder)

    def test_exact(self):
        report = self.record()
        verify(report)
        self.assertEqual(report["metrics"]["from_head"]["max"], 7)
        self.assertEqual(report["metrics"]["launch_x"]["median"], 4)
        self.assertEqual(report["metrics"]["launch_y"]["p95"], 10)
        self.assertEqual(report["metrics"]["rise"]["max"], 35)

    def test_motion(self):
        for case in (dict(xs=(107, 108, 107, 107)), dict(ys=(210, 211, 175, 175)),
                     dict(ys=(210, 190, 175, 174)), dict(ys=(210, 190, 169, 169)),
                     dict(ages=(0, .1, .19, .4)), dict(ages=(0, .1, .4, .3))):
            with self.subTest(case=case), self.assertRaises(ValueError):
                verify(self.record(**case))

    def test_lost_or_ambiguous_origin(self):
        for rows in (self.launches[:-1], self.launches + self.launches[-1:],
                     self.launches[:-1]+[self.launches[-1].replace("1,9", "2,9")],
                     self.launches[:-1]+[self.launches[-1].replace(",103,", ",nan,")]):
            self.origins.write_text("\n".join(rows)+"\n", encoding="utf8")
            with self.assertRaises(ValueError):
                self.record()

    def test_legacy_cannot_certify_new_build(self):
        self.record()
        report = trace(self.folder, legacy=True)
        self.assertNotIn("owners", report)
        with self.assertRaises(ValueError):
            verify(report)
