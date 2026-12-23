"""A different shade or an extra HUD graphic may not make a hidden vital pass."""
import copy
import unittest

import numpy as np

import porcelain
import vitals


class BoardContrast(unittest.TestCase):
    def test_dynamic_range(self):
        def rows(dark,light):
            return {str(index):{key:dict(deep=dict(median=[90,65,108],luma=dark,spread=4),
                      pearl=dict(median=[109,99,124],luma=light,spread=6),gap=light-dark)
                      for key in ("near","far")} for index in range(5)}
        porcelain.verify(rows(73,103))
        for a,b in ((78,78),(38,75),(76,153),(57,113)):
            with self.assertRaises(ValueError):
                porcelain.verify(rows(a,b))

    def test_saturated_or_occluded(self):
        data={str(index):{key:dict(deep=dict(median=[90,65,108],luma=72,spread=4),
              pearl=dict(median=[111,101,133],luma=104,spread=6),gap=32)
              for key in ("near","far")} for index in range(5)}
        porcelain.verify(data)
        for change in (dict(median=[155,35,102]),dict(spread=33)):
            altered=copy.deepcopy(data)
            altered['4']['far']['deep'].update(change)
            with self.assertRaises(ValueError):
                porcelain.verify(altered)


class Meters(unittest.TestCase):
    def test_digit_and_bar_segmentation(self):
        a=np.zeros((100,240,3),np.uint8)
        a[44:54,89:188]=[47,195,118]
        a[44:63,67:71]=252
        a[44:63,75:79]=252
        value=vitals.measure(a,120,50,True)
        self.assertEqual([value[k] for k in ("fill_px","width_px","glyphs","cap_height","stroke_px")],
                         [10,99,2,19,4])
        a[46:49,67:79]=245
        self.assertEqual(vitals.measure(a,120,50,True)["glyphs"],1)
        a[46:54,89:188]=0
        self.assertLess(vitals.measure(a,120,50,True)["fill_px"],9)
        with self.assertRaises(ValueError):
            vitals.measure(a,120,50,False)

    def test_reject_old_layout_and_orphaned_shield(self):
        rows=[]
        for i in range(5):
            row=dict(frame=str(i),sha256=str(i),split=dict(guard=dict(x=900),health=dict(x=1030)))
            for k in ["far","left","right","middle"]:
                row[k]=dict(fill_px=10,width_px=84,glyphs=2 if k=="middle" else 1,cap_height=17,stroke_px=3.)
            rows.append(row)
        vitals.verify(rows)
        for key,value in (("fill_px",4),("width_px",70),("glyphs",1),("cap_height",8),("stroke_px",1.08)):
            adjusted=copy.deepcopy(rows)
            adjusted[3]["middle"][key]=value
            with self.assertRaises(ValueError):
                vitals.verify(adjusted)
        rows[-1]["split"]["guard"]["x"]=690
        with self.assertRaises(ValueError):
            vitals.verify(rows)

