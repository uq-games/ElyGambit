"""Guard the interpretation of the 1080p Etchings capture. No gameplay data is generated."""
import unittest

import numpy as np

from review_imprints import gauges, hold_sample, regressions
from verify_signets import echo_timing


class SignetReadability(unittest.TestCase):
    def test_badge_detects_fill_not_highlights(self):
        pixels = np.zeros((85, 160, 3), np.uint8)
        pixels[12:22, 43:142] = (40, 200, 123)
        pixels[47, 12:155] = (50, 221, 120)
        pixels[56:77, 122:142] = (40, 200, 123)
        self.assertEqual(gauges(pixels), [(43, 12, 142, 22)])

    def test_sweep_origin_and_direction(self):
        y, x = np.ogrid[:650, :130]
        dx, dy = x - 67, y - 594
        radius = np.hypot(dx, dy)
        arc = (radius > 35) & (radius < 42) & (dx >= 0) & (dy <= 0)
        panel = np.zeros((650, 130, 3), np.uint8)
        panel[arc] = 255
        self.assertLess(hold_sample(panel, 67 + 187, .25)["wrong_degrees"], 5)
        self.assertGreater(hold_sample(panel[:, ::-1], 62 + 187, .25)["wrong_degrees"], 170)
        self.assertGreater(hold_sample(panel, 67 + 187, .75)["wrong_degrees"], 170)

    def test_distinct_frames_can_skip_the_effect(self):
        key = "Proc_Reward"
        good = [.067, .150, .283, .400, .533]
        self.assertEqual(echo_timing({key: good})[key], [2, 1, 9, 3, 11])
        for v in ([.067, .484, .501, .517, .542], good[1:], [0.] + good[1:]):
            with self.subTest(v=v), self.assertRaises(ValueError):
                echo_timing({key: v})

    def test_overlay_regressions(self):
        keys = ["OriginFlower", "Unity", "Story", "Reverie"] + [str(n) for n in range(16)]
        steps = [dict(coverage=n/6, wrong_degrees=4) for n in range(1, 6)]
        halo = {k: [[110, 104, 98] for i in range(5)] for k in keys}
        for i, key in enumerate(keys):
            halo[key][2][2 if i < 3 else 0] = 149
        cards = {k: dict(flash_face=dict(white=4100), selected_face=dict(white=4000), flash_lower=dict(mean=57),
                         portrait_sides=dict(bright=0), portrait_right=dict(bright=0), head_margin=dict(bright=5))
                 for k in ("Kindred", "LastBanquet", "OriginFlower", "Unity")}
        summary = dict(shots=100, above_gauges=95, smallest_clearance=3, pairs=190, similar_90=0)
        report = dict(summary=summary, cards=cards, icon_pulse=halo,
                      holds={k: steps for k in keys if k not in {"Reverie", "Story"}})
        self.assertEqual(regressions(report), [])
        tests = [(summary, "smallest_clearance", -2), (summary, "similar_90", 15),
                 (cards["Unity"]["flash_face"], "white", 8000),
                 (cards["Kindred"]["flash_lower"], "mean", 134),
                 (cards["OriginFlower"]["head_margin"], "bright", 50),
                 (cards["LastBanquet"]["portrait_right"], "bright", 23),
                 (steps[2], "coverage", .20), (steps[1], "wrong_degrees", 96),
                 (halo["Story"][2], 2, 98), (halo["Unity"][2], 1, 136), (halo["Reverie"][2], 0, 107)]
        for container, key, wrong in tests:
            with self.subTest(key=key, wrong=wrong):
                prev, container[key] = container[key], wrong
                self.assertTrue(regressions(report))
                container[key] = prev


if __name__ == "__main__":
    unittest.main()
