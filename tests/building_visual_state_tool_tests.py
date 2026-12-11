import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILDINGS = ROOT / "editable_assets" / "buildings"

SPIKES = {
    "表现物件·左慈洞府-内府·12_9": ("open", "open"),
    "表现物件·左慈洞府-内府·15_12": ("closed", "blocked"),
    "表现物件·左慈洞府-内府·24_9": ("open", "open"),
    "表现物件·左慈洞府-内府·27_12": ("closed", "blocked"),
}
OTHER_OPEN_OBJECTS = (
    "表现物件·曹袁交界-关隘六·4_5",
    "表现物件·汉中-华佗医馆·7_2",
    "表现物件·马腾墓-墓道二·4_4",
    "表现物件·四机关迷宫-机关室三·4_3",
)


class BuildingVisualStateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.visuals = json.loads((BUILDINGS / "visuals.json").read_text(encoding="utf-8"))["visuals"]
        cls.prototypes = json.loads((BUILDINGS / "prototypes.json").read_text(encoding="utf-8"))["prototypes"]
        progress = json.loads((ROOT / "editable_assets" / "story" / "map_progress.json").read_text(encoding="utf-8"))
        cls.progress = progress["maps"]["左慈洞府/内府"]

    def test_spike_overlay_shows_the_retracted_frame_only_while_the_cell_is_open(self):
        for identity, (default_state, _) in SPIKES.items():
            part = self.prototypes[identity]["parts"][0]
            visual = self.visuals[identity]["parts"][part["name"]]
            self.assertEqual(part["default_state"], default_state, identity)
            self.assertEqual(visual["frame"], 71, identity)
            self.assertTrue(visual["presentation_only"], identity)
            self.assertEqual(visual["visible_when"], "open", identity)

    def test_initial_spike_passage_matches_the_building_state(self):
        for identity, (default_state, passage) in SPIKES.items():
            origin = identity.rsplit("·", 1)[1].replace("_", ",")
            x, y = (int(value) for value in origin.split(","))
            initial = next(
                row
                for row in self.progress
                if row.get("when") is True and row["x"] == x and row["y"] == y
            )
            self.assertEqual(initial["passage"], passage, identity)
            self.assertEqual(default_state, "open" if passage == "open" else "closed", identity)

    def test_other_default_open_presentation_objects_keep_their_visibility(self):
        for identity in OTHER_OPEN_OBJECTS:
            part = self.prototypes[identity]["parts"][0]
            visual = self.visuals[identity]["parts"][part["name"]]
            self.assertEqual(part["default_state"], "open", identity)
            self.assertEqual(visual["visible_when"], "open", identity)

    def test_toggled_spike_stays_blocked_while_visible(self):
        # A newly closed spike cell must be blocked, not conditional: holding
        # Cancel allows conditional passage and would let the player stand on
        # the visible spikes.
        toggles = {
            "进度·左慈洞府-内府·音效·其二": (12, 9, 15, 12),
            "进度·左慈洞府-内府·音效·其三": (24, 9, 27, 12),
        }
        for flag, (closed_x, closed_y, open_x, open_y) in toggles.items():
            rows = [row for row in self.progress if row.get("when") == {"flag": flag}]
            closed = next(row for row in rows if row["x"] == closed_x and row["y"] == closed_y)
            opened = next(row for row in rows if row["x"] == open_x and row["y"] == open_y)
            self.assertEqual(closed["passage"], "blocked", flag)
            self.assertEqual(opened["passage"], "open", flag)


if __name__ == "__main__":
    unittest.main()
