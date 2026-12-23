"""Release B uses the same fixed response for every combatant, irrespective of screen density."""
import unittest

from audit import HERE, check_readability, read


class Clarity(unittest.TestCase):
    def setUp(self):
        self.combat = read(HERE / "Systems.json")
        self.signets = read(HERE / "Signets.json")
        self.profiles = read(HERE / "Readability.json")

    def audit(self):
        return check_readability(self.combat, self.signets, self.profiles)

    def test_debris(self):
        # Baseline from 2026-12-21. Sum the burst sizes of all motes once per authored layer.
        totals = self.audit()
        for key, before in (("battle", 2287), ("signets", 284)):
            self.assertLessEqual(abs(totals[key] / before - .35), .02)

    def test_unmapped(self):
        self.combat["GriseoAdult.Knight"].pop("profile")
        with self.assertRaisesRegex(ValueError, "Missing response"):
            self.audit()

    def test_unrestrained(self):
        self.profiles["Aura"]["coverage"] = .5
        with self.assertRaisesRegex(ValueError, "tiers"):
            self.audit()

    def test_lost_border(self):
        self.combat["Corruption.Pulse"]["layers"][0]["emphasis"] = .5
        with self.assertRaisesRegex(ValueError, "Lost danger border"):
            self.audit()

    def test_zero(self):
        self.signets["Signet.DuskStreet"]["layers"][-1]["count"] = 0
        with self.assertRaisesRegex(ValueError, "Invalid layer"):
            self.audit()

    def test_signet_priority(self):
        self.signets["Signet.Helix"]["profile"] = "Trigger"
        with self.assertRaisesRegex(ValueError, "Wrong signet"):
            self.audit()

    def test_typo(self):
        self.profiles["Guard"]["satuartion"] = .52
        with self.assertRaisesRegex(ValueError, "Invalid response"):
            self.audit()
