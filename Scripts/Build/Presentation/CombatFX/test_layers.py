import unittest
from layers import compare, compare_live
import tempfile
from pathlib import Path


class SimulatedLayers(unittest.TestCase):
    spec=dict(material="Prism",flight=True,units=437,count=1)
    frame=dict(n=1,width=437.,height=437.,age=.312,axis=1.,facing=-2.)

    def test_live(self):
        self.assertEqual(compare(self.spec,self.frame),[])

    def test_compiled_but_invisible(self):
        failed=dict(self.frame,width=0.,height=0.,axis=0.)
        self.assertEqual(compare(self.spec,failed),["width","height","axis"])

    def test_unlit(self):
        self.assertEqual(compare(self.spec,dict(self.frame,age=0.)),["lifetime"])

    def test_missing_particle(self):
        self.assertIn("count",compare(self.spec,dict(self.frame,n=0)))

    def test_floor_not_tilted(self):
        ground=dict(self.spec,flight=False,floor=True)
        self.assertEqual(compare(ground,self.frame),["facing"])
        self.assertFalse(compare(ground,dict(self.frame,facing=1.)))

    def test_wrong_way(self):
        self.assertEqual(compare(self.spec,dict(self.frame,axis=-1.)),["axis"])


    def test_actual_shot_inputs(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            line="FX particle={scene}_Corruption_Basic_03 layer={layer} count=1 size=437.00x437.00 age=0.26 flight=V(X=1) axis=V(X=1) dot=0.9982"
            spec={"Corruption.Basic":{"layers":[dict(self.spec,name=k) for k in ("Shaft","Tip")]}}
            for scene in ("Shared","Forge","Prism","Ocean","Canvas","Enrage","Abyss","Mirror"):
                (root/scene).mkdir()
                lines=[line.format(scene=scene,layer=k) for k in ("Shaft","Tip")] if scene in ("Enrage","Abyss","Mirror") else []
                (root/scene/"automation.log").write_text("\n".join(lines),"utf8")
            self.assertEqual(len(compare_live(root,spec)["Corruption.Basic"]),3)
            log=root/"Enrage"/"automation.log"
            original=log.read_text("utf8")
            log.write_text(original.replace("437.00x437.00","0.00x0.00",1),"utf8")
            with self.assertRaisesRegex(ValueError,"Invalid live"):
                compare_live(root,spec)
            log.write_text(original.splitlines()[0],"utf8")
            with self.assertRaisesRegex(ValueError,"Partial"):
                compare_live(root,spec)
