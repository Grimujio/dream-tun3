import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / "editable_assets" / "documents" / "json" / "battle_art.json"

# These fields address the battle viewport directly.  The limits are deliberately
# upper bounds only: a few effects intentionally start above or beside the viewport.
ABSOLUTE_FIELDS = {
    "poison_mist": (("placements", ((1, 256), (2, 144))),),
    "escape_smoke": (("placements", ((1, 256), (2, 144), (3, 256))),),
    "frost_pulse": (("placements", ((1, 256), (2, 144))),),
    "serpent_scene": (("placements", ((0, 256), (1, 144))),),
    "sword_servant": (("placements", ((0, 256), (1, 144))),),
    "wind_portrait": (("placements", ((0, 256), (1, 144))),),
    "monk_scene": (("placements", ((0, 256), (1, 144))),),
    "sky_figure": (("placements", ((0, 256), (1, 144))),),
    "row_storm": (("placements", ((0, 256), (1, 144))),),
    "ice_veil": (("placements", ((0, 256), (1, 144))),),
    "summon_portrait": (("placements", ((0, 256), (1, 144))),),
    "summon_scene": (("placements", ((0, 256), (1, 144))),),
    "falling_sparks": (("placements", ((0, 256), (1, 144))),),
    "staggered_tempest": (("placements", ((1, 256), (2, 144))),),
    "wind_field": (("placements", ((0, 144),)),),
    "snow_field": (("placements", ((1, 144),)), ("snowflakes", ((0, 256), (1, 144)))),
    "horizontal_gusts": (("placements", ((1, 144),)),),
    "rising_shower": (("impacts", ((0, 256), (1, 144))),),
    "rock_volley": (("placements", ((2, 144),)),),
}


class BattleArtViewportTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.art = json.loads(ART.read_text(encoding="utf-8"))

    def test_rock_volley_uses_viewport_vertical_anchors(self):
        effect = self.art["skill_effects"]["47"]
        self.assertEqual(effect["family"], "rock_volley")
        self.assertEqual([row[2] for row in effect["placements"]], [72, 128, 112, 136, 80, 104, 120, 88])

    def test_known_absolute_coordinates_stay_inside_the_viewport_upper_bounds(self):
        for identity, effect in self.art["skill_effects"].items():
            family = effect["family"]
            for key, columns in ABSOLUTE_FIELDS.get(family, ()):
                if family == "falling_sparks" and not effect.get("group"):
                    continue
                if family == "staggered_tempest" and effect.get("relative", True):
                    continue
                for row_index, row in enumerate(effect.get(key, [])):
                    for column, limit in columns:
                        location = f"skill {identity} {family} {key}[{row_index}][{column}]"
                        self.assertLessEqual(row[column], limit, location)

    def test_item_effects_have_no_absolute_viewport_family(self):
        for identity, effect in self.art["item_effects"].items():
            self.assertNotIn(effect["family"], ABSOLUTE_FIELDS, f"item {identity}")


if __name__ == "__main__":
    unittest.main()
