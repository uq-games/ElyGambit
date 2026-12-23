"""The coloured centre must stay visible after it has cleared the chest."""
import unittest

from PIL import Image
from review_flights import check_refraction, refraction, W, H


class Ricochet(unittest.TestCase):
    def test_violet_core_between_impacts(self):
        core = refraction(Image.new('RGB',(W,H),(181,112,232)))
        self.assertEqual(core, dict(red=0,crystal=361))
        contact = dict(red=0,crystal=0)
        check_refraction([contact,contact,core,core,contact])

    def test_far_gauge(self):
        image = Image.new('RGB',(W,H),(181,112,232))
        image.paste((211,66,47),(0,H//2-5,W,H//2+5))
        points = [dict(red=0,crystal=118) for _ in range(5)]
        points[3] = refraction(image)
        self.assertEqual(points[3]['red'],190)
        with self.assertRaisesRegex(ValueError,"obstructed"):
            check_refraction(points)

    def test_lost_in_white_rain(self):
        with self.assertRaisesRegex(ValueError,"obstructed"):
            check_refraction([refraction(Image.new('RGB',(W,H),(255,249,255)))]*5)
