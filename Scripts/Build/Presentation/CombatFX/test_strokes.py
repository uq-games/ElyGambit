"""Exercise stroke geometry rules independently from the twelve trajectory tests."""
from unittest import TestCase
from strokes import geometry


class Strokes(TestCase):
    def setUp(self):
        self.live = [dict(root=(12., 13.), tip=(12., 13.+i*10.), cm=i*80., width=24., axis_z=-1., board=20.)
                     for i in range(1,6)]
        self.after = [dict(root=(12., 13.), tip=(12., 73.), cm=480., width=w, axis_z=-1., board=20.)
                      for w in (24., 23., 18., 15., 9.)]

    def test_whole_stroke(self):
        geometry("Skyfall",480.,self.live,self.after)

    def test_upside_down(self):
        self.live[0]["axis_z"]=1.
        with self.assertRaisesRegex(ValueError,"Downward leader"):
            geometry("Skyfall",480.,self.live,self.after)

    def test_drifting_tip(self):
        self.after[2]["tip"]=(12.,88.)
        with self.assertRaisesRegex(ValueError,"moved"):
            geometry("Skyfall",480.,self.live,self.after)

    def test_frozen_effect(self):
        self.after[4]["width"]=24.
        with self.assertRaisesRegex(ValueError,"not fading"):
            geometry("Skyfall",480.,self.live,self.after)

    def test_ground_must_be_close_and_horizontal(self):
        for r in self.live+self.after:
            r["axis_z"]=0.
        geometry("Paint",480.,self.live,self.after)
        self.live[2]["board"]=80.
        with self.assertRaisesRegex(ValueError,"detached from floor"):
            geometry("Paint",480.,self.live,self.after)
