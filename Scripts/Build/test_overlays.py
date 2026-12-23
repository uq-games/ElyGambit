"""Account for HUD occlusion without mistaking gauges for UE warnings."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import numpy as np
import review_overlays as scan


def pixels():
    return np.zeros((240, 1024, 3), dtype=np.uint8)


class WarningTests(unittest.TestCase):
    def test_whole_line(self):
        image = pixels()
        image[130:141, 11:570:3, 0] = 250
        self.assertIsNotNone(scan.find_warning(image))

    def test_boss_panel_splits_a_line(self):
        image = pixels()
        image[132:142, 11:27:3, 0] = 240
        image[135:142, 382:565:2, 0] = 229
        box = scan.find_warning(image)
        self.assertIsNotNone(box)
        self.assertLessEqual(box[0], 11)
        self.assertGreaterEqual(box[2], 565)

    def test_wrong_row_and_health_strip(self):
        image = pixels()
        image[127:131, 11:27:3, 0] = 239
        image[133:143, 383:565:2, 0] = 226
        image[179:192, :566, 0] = 249
        self.assertIsNone(scan.find_warning(image))

    def test_setup_is_checked_without_losing_sheet_digest(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            d = root / "Encounter"
            sheets = d / "Sheets"
            sheets.mkdir(parents=True)
            (d / "Encounter_Board.png").touch()
            (sheets / "frames.json").write_text(json.dumps({"samples": {
                "hit": [{"file": "hit.png", "sha256": "expected"}]}}), "utf8")
            with patch.object(scan, "inspect", return_value=("checked", None)) as inspect:
                report = scan.examine(root, direct=False, boards=True)
                self.assertEqual(report["samples"], 2)
                inspect.assert_any_call(d / "hit.png", "expected")
                inspect.assert_any_call(d / "Encounter_Board.png", None)


if __name__ == "__main__":
    unittest.main()
