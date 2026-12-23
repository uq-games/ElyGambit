import unittest

from review_flights import check_wing


class WingFace(unittest.TestCase):
    def test_full_profile(self):
        check_wing("test", 20, {f"{i:02d}": .947 for i in range(1, 6)})

    def test_end_on(self):
        shots = {f"{i:02d}": .947 for i in range(1, 6)}
        shots["04"] = .12
        with self.assertRaisesRegex(ValueError, "Bank lost"):
            check_wing("test", 20, shots)

    def test_missing(self):
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            check_wing("test", 20, {"02": 1.})
