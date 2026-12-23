from copy import deepcopy
import unittest

import numpy as np

from vane import NAMES, check, samples


class ChargeWindows(unittest.TestCase):
    def setUp(self):
        left = dict(pale=252, largest=123, cool=1017, blue=1511)
        right = dict(pale=1823, largest=470, cool=2413, blue=4304)
        self.data = {name:deepcopy([left,right]) for name in NAMES}
        check(self.data)

    def test_opaque_single_frame(self):
        self.data[NAMES[-1]][0]["largest"] = 1513
        with self.assertRaises(ValueError):
            check(self.data)

    def test_missing_event(self):
        self.data.pop(NAMES[3])
        with self.assertRaises(ValueError):
            check(self.data)

    def test_solid_pale_strip(self):
        rgb = np.full((1080,1920,3),55,np.uint8)
        rgb[379:397,745:793] = (191,182,212)
        self.assertEqual(samples(rgb)[0]["largest"],864)

    def test_empty_or_wrong_colour(self):
        self.data[NAMES[1]][0]["cool"] = 0
        with self.assertRaises(ValueError):
            check(self.data)

    def test_missing_opposite_arm(self):
        self.data[NAMES[4]][1]["cool"] = 1300
        with self.assertRaises(ValueError):
            check(self.data)

    def test_rescaled(self):
        with self.assertRaises(ValueError):
            samples(np.zeros((720,1280,3),np.uint8))
