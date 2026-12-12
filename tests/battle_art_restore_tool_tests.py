import json
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from battle_art import background_entries, effect_frames, validate_restore_tables, validate_restore_timing
from character_runtime import validate_clip_stops

ART = ROOT / "editable_assets" / "documents" / "json" / "battle_art.json"
BACKGROUND_FOLDER = ROOT / "editable_assets" / "graphics" / "battle_backgrounds"
EXPECTED = {
    "65": (3, 3),
    "66": (3, 5),
    "67": (3, 3),
    "69": (5, 3),
    "74": (3, 2),
}


class BattleArtRestoreTests(unittest.TestCase):
    def test_explicit_clip_endings(self):
        validate_clip_stops(self.art)
        flags = []
        def collect(value):
            if isinstance(value, dict):
                if "clear_on_stop" in value:
                    flags.append(value["clear_on_stop"])
                for child in value.values():
                    collect(child)
            elif isinstance(value, list):
                for child in value:
                    collect(child)
        collect(self.art)
        self.assertEqual((len(flags), sum(flags)), (119, 77))
        for old in (249, 251, 255):
            with self.assertRaises(ValueError):
                validate_clip_stops({"frames": [[1, 2]], "terminal": old})
            with self.assertRaises(ValueError):
                validate_clip_stops({"clear_on_stop": old})

    def test_effect_stages_accept_noncontiguous_frame_ids(self):
        effect = {"family": "sword_servant", "stage_frames": [999, 3, 101]}
        self.assertEqual(effect_frames(effect), {999, 3, 101})
        for invalid in ([], [3, 4], [0, 2, 5], [True, 2, 3]):
            with self.assertRaises(ValueError):
                effect_frames(dict(effect, stage_frames=invalid))

    def test_backgrounds_bind_sparse_encounter_ids(self):
        entries = {"65535": {}, "0": {}, "257": {}}
        art = {"backgrounds": {key: {} for key in reversed(entries)}}
        with patch("battle_art.manifest", return_value={"backgrounds": entries}):
            self.assertEqual(background_entries(BACKGROUND_FOLDER, art), entries)
            del art["backgrounds"]["257"]
            with self.assertRaisesRegex(ValueError, r"backgrounds \['257'\] differ"):
                background_entries(BACKGROUND_FOLDER, art)
        self.assertEqual(set(background_entries(BACKGROUND_FOLDER, self.art)), set(self.art["backgrounds"]))

    def test_background_ids_require_canonical_unsigned_decimal_keys(self):
        for key in ("", "00", "01", "-1", "+1", "1 ", "1.0", "１", "65536", 1):
            with self.subTest(key=key):
                bad = {key: {}}
                with self.assertRaisesRegex(ValueError, "battle_art.json/backgrounds: invalid background ID"):
                    background_entries(BACKGROUND_FOLDER, {"backgrounds": bad})
                with patch("battle_art.manifest", return_value={"backgrounds": bad}):
                    with self.assertRaisesRegex(ValueError, "manifest.json: invalid background ID"):
                        background_entries(BACKGROUND_FOLDER, {"backgrounds": {"1": {}}})
        with self.assertRaisesRegex(ValueError, "expected an object keyed by encounter ID"):
            background_entries(BACKGROUND_FOLDER, {"backgrounds": [{"palette": []}]})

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
