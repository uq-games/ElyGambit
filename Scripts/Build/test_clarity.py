"""Contract for native screenshot metrics. Synthetic data never enters the review gallery."""
import unittest
import numpy as np

from review_clarity import METHOD, measure, stats, compare


class ClarityTests(unittest.TestCase):
    def test_diagonal_and_separate_areas(self):
        image = np.zeros((1080, 1920, 3), np.uint8)
        image[0, 0] = 255  # outside the crop
        image[100, 100] = 217
        image[101, 101] = 185
        image[105, 105] = 210
        image[200, 105] = (255, 0, 0)
        self.assertEqual(measure(image, (100, 100, 652, 652)), dict(light=3, pale=1, vivid=1, block=2))
        with self.assertRaises(ValueError):
            measure(image, (0, -1, 552, 551))
        with self.assertRaises(ValueError):
            measure(image[::2, ::2], (0, 0, 552, 552))

    def test_sum_of_peaks(self):
        def report(one, two):
            def cue(value):
                return dict(samples=[dict(light=n, pale=0, vivid=0, block=n) for n in [1, 1, value, 1, 1]])
            items = dict(A=cue(one), B=cue(two))
            return dict(metric=METHOD, events=items, all=stats(items.values()))

        before = report(10, 30)
        after = report(4, 6)
        delta = compare(before, after)
        self.assertEqual(delta["light"]["percent"], -75)
        self.assertIsNone(delta["pale"]["percent"])
        del before["events"]["A"]
        with self.assertRaises(ValueError):
            compare(before, after)
