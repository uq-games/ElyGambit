import unittest
from subject import verify


class FocalContrast(unittest.TestCase):
    def test_full_bar_is_readable(self):
        verify(dict(bar=[63.,64.,65.,64.,63.],enemy=[64.5]*5))

    def test_own_bar(self):
        with self.assertRaisesRegex(ValueError,"health bar"):
            verify(dict(bar=[25.25,39.,39.75,63.75,63.75]))

    def test_far_bar(self):
        with self.assertRaisesRegex(ValueError,"Enemy meter"):
            verify(dict(enemy=[8.75]+[64.5]*4))

    def test_between_rows(self):
        visible=dict(area=6400,x=972.,y=350.)
        verify(dict(received=[visible]*3))
        for wrong in (dict(area=6579,x=661.,y=355.),dict(area=0,x=None,y=None),
                      dict(area=6400,x=972.,y=247.),dict(area=3100,x=972.,y=350.)):
            with self.assertRaisesRegex(ValueError,"centre hero"):
                verify(dict(received=[wrong]*3))

    def test_stay_near_recipient(self):
        verify(dict(garden_focus=dict(area=8301,x=977.3)))
        for count,mid in ((0,None),(2078,1080.),(9102,1065.),(502,960.)):
            with self.assertRaisesRegex(ValueError,"shifted"):
                verify(dict(verdict_focus=dict(area=count,x=mid)))

    def test_neighbours(self):
        valid=[[65.5,65.5,63.5]]*5
        verify(dict(garden_bars=valid))
        for wrong in ([11.5,51.75,63.5],[65.5,64.5,28.25],[65.5,58.25,63.5],[65.5,float("nan"),63.5]):
            with self.assertRaisesRegex(ValueError,"Neighbouring"):
                verify(dict(garden_bars=[wrong]+valid[1:]))
        with self.assertRaisesRegex(ValueError,"Neighbouring"):
            verify(dict(verdict_bars=valid[1:]))

    def test_retain_initial_strike(self):
        frame=dict(dark=45.,green=27.,warm=16.)
        white=dict(dark=0.,green=83.,warm=0.)
        clean=dict(dark=98.,green=0.,warm=82.)
        verify(dict(body=[white]+[frame]*3+[clean]))
        with self.assertRaisesRegex(ValueError,"Target obscured"):
            verify(dict(body=[white]*4+[clean]))
        with self.assertRaisesRegex(ValueError,"Lost discharge"):
            verify(dict(body=[clean]*5))
        with self.assertRaisesRegex(ValueError,"displaced"):
            verify(dict(body=[frame]*5))

