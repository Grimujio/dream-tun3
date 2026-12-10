import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from combat_compiler import validate_encounters


def minimal_documents(members):
    return {
        "encounters.json": {
            "schema": 2,
            "encounters": [{
                "music": 6,
                "can_escape": True,
                "allow_defeat": False,
                "choice_count": 1,
                "formations": [{"choice": 0, "members": members}],
            }],
            "map_encounters": {},
        },
        "battle_art.json": {"enemies": {"1": {"width": 32, "height": 40}}},
    }


class EncounterBoundsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        source = ROOT / "editable_assets"
        cls.encounters = json.loads((source / "encounters" / "encounters.json").read_text(encoding="utf-8"))
        cls.art = json.loads((source / "documents" / "json" / "battle_art.json").read_text(encoding="utf-8"))
        cls.sizes = {int(key): (row["width"], row["height"]) for key, row in cls.art["enemies"].items()}

    def members(self, kind, choice):
        formation = next(row for row in self.encounters["encounters"][kind]["formations"] if row["choice"] == choice)
        return [(row["enemy"], row["x"], row["y"]) for row in formation["members"]]

    def test_production_members_stay_inside_the_battle_viewport(self):
        for kind, encounter in enumerate(self.encounters["encounters"]):
            for formation in encounter["formations"]:
                for index, member in enumerate(formation["members"]):
                    width, height = self.sizes[member["enemy"]]
                    location = f"kind {kind} choice {formation['choice']} member {index}"
                    self.assertGreaterEqual(member["y"], 0, location)
                    self.assertLessEqual(member["y"] + height, 144, location)
                    self.assertLessEqual(member["x"] + width, 176, location)

    def test_original_swaps_and_taodong_bosses_keep_their_anchor(self):
        self.assertEqual(self.members(46, 2), [(102, 0, 0), (102, 64, 16)])
        self.assertEqual(self.members(31, 2), [(65, 64, 0), (65, 72, 40), (66, 0, 40), (66, 16, 0)])
        self.assertEqual(self.members(45, 5), [(99, 0, 0), (99, 104, 40)])
        self.assertEqual(self.members(76, 0), [(139, -4, 8)])
        self.assertEqual(self.members(77, 0), [(140, 24, 0)])
        self.assertEqual(self.members(78, 0), [(141, 24, 16)])
        self.assertEqual(self.members(79, 0), [(142, 16, 24)])

    def test_validator_rejects_members_that_leave_the_battle_viewport(self):
        member = {"enemy": 1, "x": 0, "y": 0}
        validate_encounters(minimal_documents([dict(member)]), 1)
        with self.assertRaisesRegex(ValueError, "enemy bottom leaves the battle viewport"):
            validate_encounters(minimal_documents([{**member, "y": 105}]), 1)
        with self.assertRaisesRegex(ValueError, "enemy right edge leaves the battle viewport"):
            validate_encounters(minimal_documents([{**member, "x": 145}]), 1)
        with self.assertRaisesRegex(ValueError, "enemy y must stay inside the battle viewport"):
            validate_encounters(minimal_documents([{**member, "y": -1}]), 1)


if __name__ == "__main__":
    unittest.main()
