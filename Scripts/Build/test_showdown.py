"""Negative controls for the log checker, never used as performance samples."""
from pathlib import Path
import unittest

from verify_showdown import checked_rounds, card_source, shop_sources, readbacks


def synthetic():
    sequence = []
    for i in range(1, 6):
        win = i == 5
        motif, mesh, family, scale = (("Rose", "RoseLyre", "Crystal", 1.08) if win else
                                      ("Thorn", "VoidMandible", "Corruption", .92))
        skip = i in {2, 3, 4}
        sequence.extend([
            "system=NS_KillSkywardV3 at=board",
            f"begin stage={i} win={int(win)} lethal=1 hold=.9 release=.28 rate=.48 start=.567",
            "challenge t=0.01", f"system=NS_Showdown_{motif}Draw", f"system=NS_{family}Flash_R2",
            f"system=NS_{family}Projectile_R2", f"system=NS_Showdown_{motif}Wake",
            "launch t=1.15 hand=socket distance=4621",
            f"apex t=1.56 mesh=SM_Flight_{mesh} scale={scale} normal=.880",
            f"system=NS_{family}Hit_R2", f"system=NS_Showdown_{motif}Hit",
            f"impact t=1.95 count={i}", "response t=2.21",
            "skip t=2.58" if skip else "recover t=3.25", "stop t=2.58" if skip else "stop t=4.28"])
    return "\n".join("LogTemp: Display: EG showdown " + s for s in sequence)


class TestShowdown(unittest.TestCase):
    def test_source(self):
        self.assertEqual(card_source(Path(__file__).resolve().parents[2])["import_md5"],
                         "6686a7ba4611a94a5117fee9ecfcda4d")

    def test_shop_prints(self):
        imported = shop_sources(Path(__file__).resolve().parents[2])
        self.assertEqual(imported["figure"]["import_md5"], "7a4894a92728d38fd715c9cfad5dcd23")
        self.assertEqual(imported["back"]["import_md5"], "f86b006d97b21287bdba0be9f3ef619a")

    def test_window_identity_and_order(self):
        lines = ["LogTemp: Display: EG Slate readback frame=18 extent=1926x1086 format=2 file=Offer_01.png",
                 "LogTemp: Display: EG Slate readback frame=19 extent=1926x1086 format=2 file=Offer_02.png"]
        text = "\n".join(lines)
        samples = {"Offer": [.04, .15]}
        self.assertEqual(readbacks(text, samples)["Offer_02"]["frame"], 19)
        for wrong in [lines[0], "\n".join(reversed(lines)), text.replace("19 ", "18 "),
                      text.replace("1926", "1200"), text.replace("Offer_02", "Offer_01")]:
            with self.subTest(wrong=wrong), self.assertRaises(ValueError):
                readbacks(wrong, samples)

    def test_both_sides(self):
        self.assertEqual(len(checked_rounds(synthetic(), "Showdown")), 5)

    def test_failures(self):
        text = synthetic()
        for source, wrong in [
            ("hold=.9", "hold=.89"), ("start=.567", "start=.54"), ("win=1", "win=0"),
            ("lethal=1", "lethal=0"), ("count=2", "count=1"), ("stage=3", "stage=4"),
            ("ThornWake", "RoseWake"), ("RoseHit", "ThornHit"), ("impact t=1.95", "impact t=1.92"),
            ("CrystalHit_R2", "CrystalFlash_R2"), ("apex t=", "missing t="),
            ("_RoseLyre", "_VoidMandible"), ("normal=.880", "normal=.11"),
            ("scale=0.92", "scale=.4"), ("hand=socket", "hand=None"),
            ("skip t=2.58", "skip t=2.15"), ("stop t=4.28", "stop t=4.31"),
            ("response t=2.21", "challenge t=.001"), ("response t=2.21", "response t=2.18")]:
            with self.subTest(source=source, wrong=wrong), self.assertRaises(ValueError):
                self.assertIn(source, text)
                checked_rounds(text.replace(source, wrong, 1), "Showdown")

    def test_residue(self):
        for signal in ("system=NS_KillSkywardV3 at=board", "system=NS_CrystalHit_R2", "impact t=1.95 count=6"):
            with self.subTest(signal=signal), self.assertRaises(ValueError):
                checked_rounds(synthetic() + "\nLogTemp: Display: EG showdown " + signal, "Showdown")


if __name__ == "__main__":
    unittest.main()
