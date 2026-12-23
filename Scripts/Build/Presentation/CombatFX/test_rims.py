"""Calibration checks for the independent pixel readback in rims.py."""
import unittest
import numpy as np
from rims import edges


class MarkerReadback(unittest.TestCase):
    def setUp(self):
        self.image = np.zeros((40,400,3),np.uint8)
        self.rgb = {"Pulse":(253,103,183),"Spread":(236,172,133),"Flower":(236,172,133),"Mimic":(240,161,235)}

    def bar(self, start, color, width=4):
        self.image[:,start:start+width]=color

    def test_disjoint_inner_art_and_thin_highlights(self):
        for cue,color in self.rgb.items():
            with self.subTest(cue=cue):
                self.image.fill(0)
                for x in (67,108,148,253,329):
                    self.bar(x,color)
                self.bar(363,color,1)
                self.assertEqual(edges(self.image,200,20,cue),(131,131))

    def test_one_sided_is_not_a_marker(self):
        self.bar(71,self.rgb["Pulse"])
        with self.assertRaisesRegex(ValueError,"Missing"):
            edges(self.image,200,20,"Pulse")

    def test_asymmetry_survives(self):
        self.bar(80,self.rgb["Spread"])
        self.bar(302,self.rgb["Spread"])
        self.assertEqual(edges(self.image,200,20,"Spread"),(118,104))

    def test_no_color_key(self):
        self.image.fill(254)
        for cue in self.rgb:
            with self.assertRaisesRegex(ValueError,"Missing"):
                edges(self.image,200,20,cue)

    def test_outside(self):
        with self.assertRaisesRegex(ValueError,"outside"):
            edges(self.image,132,20,"Pulse")


if __name__=="__main__":
    unittest.main()
