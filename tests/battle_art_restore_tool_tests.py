import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from battle_art import validate_restore_tables, validate_restore_timing

ART = ROOT / "editable_assets" / "documents" / "json" / "battle_art.json"
EXPECTED = {
    "65": (3, 3),
    "66": (3, 5),
    "67": (3, 3),
    "69": (5, 3),
    "74": (3, 2),
}


class BattleArtRestoreTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.art = json.loads(ART.read_text(encoding="utf-8"))

    def test_expensive_summons_state_their_restore_timing(self):
        for identity, expected in EXPECTED.items():
            effect = self.art["skill_effects"][identity]
            self.assertEqual((effect["restore_delay"], effect["restore_cycles"]), expected, identity)

    def test_production_effect_tables_satisfy_the_restore_contract(self):
        validate_restore_tables(self.art)
        for identity, effect in self.art["skill_effects"].items():
            if effect["family"] == "centered_sigils":
                self.assertIn("restore_cycles", effect, identity)

    def test_optional_fields_default_at_the_decode_boundary(self):
        validate_restore_timing({"family": "summon_scene"}, "battle_art.json/skill_effects/example")
        validate_restore_timing(
            {"family": "sky_figure", "restore_delay": 1, "restore_cycles": 255},
            "battle_art.json/skill_effects/example",
        )

    def test_centered_sigils_require_an_explicit_cycle_count(self):
        with self.assertRaisesRegex(ValueError, "centered sigils require an explicit cycle count"):
            validate_restore_timing({"family": "centered_sigils"}, "battle_art.json/skill_effects/example")

    def test_authored_values_must_be_integers_from_one_through_255(self):
        for key in ("restore_delay", "restore_cycles"):
            for value in (0, -1, 256, True, 1.5, "3", None):
                with self.subTest(key=key, value=value):
                    with self.assertRaisesRegex(ValueError, "expected an integer in 1..255"):
                        validate_restore_timing(
                            {"family": "summon_scene", key: value}, "battle_art.json/skill_effects/example"
                        )


if __name__ == "__main__":
    unittest.main()
