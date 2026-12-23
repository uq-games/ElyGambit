import tempfile
from pathlib import Path
import unittest
import numpy as np
from PIL import Image
import shafts

class RenderedFlightTests(unittest.TestCase):
    @staticmethod
    def flight(error=2, tip=.08):
        return [dict(area=378, length=71, error=error, tip=tip, stretch=5.2)]*5

    def complete(self):
        return {key:self.flight() for key in shafts.CASES}

    def test_aligned(self):
        shafts.verify(self.complete())

    def test_sideways(self):
        bad = self.complete()
        bad["Prism_Aponia_Projectile"]=self.flight(error=57)
        with self.assertRaisesRegex(ValueError, "Aponia"):
            shafts.verify(bad)

    def test_wrong_end(self):
        bad = self.complete()
        bad["Enrage_Corruption_Basic"]=self.flight(tip=-.09)
        with self.assertRaisesRegex(ValueError, "Enrage"):
            shafts.verify(bad)

    def test_dull_orb(self):
        bad = self.complete()
        bad["Shared_Monster_Eye_Blast"]=[None]*5
        with self.assertRaisesRegex(ValueError, "Eye"):
            shafts.verify(bad)

    def test_round_ball(self):
        bad = self.complete()
        bad["Shared_Monster_Eye_Blast"]=[dict(self.flight()[0],stretch=1.12)]*5
        with self.assertRaisesRegex(ValueError, "Eye"):
            shafts.verify(bad)

    def test_missing(self):
        bad = self.complete()
        bad.pop("Canvas_Griseo_Projectile")
        with self.assertRaisesRegex(ValueError,"Griseo"):
            shafts.verify(bad)


    def test_pixel_orientation_and_tip(self):
        with tempfile.TemporaryDirectory() as where:
            path=Path(where)/"sample.png"
            at=np.array([960,540])
            for dx,dy in [(1,0),(-3,4),(-4,-3),(0,1),(0,-1)]:
                axis=np.array([dx,dy])/np.hypot(dx,dy)
                yy,xx=np.mgrid[-85:85,-85:85]
                x,y=axis
                along=xx*x+yy*y
                across=np.abs(xx*y-yy*x)
                stroke=(np.abs(along)<58)&(across<4)
                barb=(np.abs(along-32)+across*1.4<24)
                visible=along[stroke|barb]
                expected=float((visible.mean()-(visible.min()+visible.max())*.5)/np.ptp(visible))
                rgb=np.zeros((1080,1920,3),dtype=np.uint8)
                rgb[455:625,875:1045][stroke|barb]=(246,18,136)
                Image.fromarray(rgb).save(path)
                head=shafts.sample(path,"boss",at,axis)
                tail=shafts.sample(path,"boss",at,-axis)
                self.assertAlmostEqual(head["tip"],expected,delta=.00051)
                self.assertAlmostEqual(tail["tip"],-expected,delta=.00051)
                self.assertLess(head["error"],1)
                self.assertGreater(head["tip"],.07)
                self.assertLess(tail["tip"],-.07)
                self.assertGreater(shafts.sample(path,"boss",at,np.array([-y,x]))["error"],89)
