import copy
import csv
import io
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from combat_compiler import NGPLUS_FIELDS, parse_ngplus, read_speed_roles, validate_encounter_gold, validate_ngplus


def csv_text(rows, fields=NGPLUS_FIELDS):
    buffer = io.StringIO()
    writer = csv.DictWriter(buffer, fieldnames=fields, lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
    return buffer.getvalue()


class PlaythroughTableTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        source = ROOT / "editable_assets"
        cls.enemies = json.loads((source / "enemies" / "enemies.json").read_text(encoding="utf-8"))
        cls.roles = read_speed_roles(source)
        cls.text = (source / "enemies" / "ngplus.csv").read_text(encoding="utf-8-sig")
        cls.rows = list(csv.DictReader(io.StringIO(cls.text)))
        cls.document = parse_ngplus(cls.text, "enemies/ngplus.csv", cls.enemies)

    def parse(self, rows, fields=NGPLUS_FIELDS):
        return parse_ngplus(csv_text(rows, fields), "enemies/ngplus.csv", self.enemies)

    def test_formation_gold_sum_counts_each_enemy_instance(self):
        encounters = {"encounters": [{"id": 700, "formations": [
            {"choice": 1, "members": [{"enemy": 255}, {"enemy": 255}, {"enemy": 256}]}
        ]}]}
        enemies = {255: {"gold_reward": (1 << 63) - 1}, 256: {"gold_reward": 1}}
        validate_encounter_gold(encounters, enemies)
        enemies[256]["gold_reward"] = 2
        with self.assertRaisesRegex(ValueError, "700/formations/1: total gold reward exceeds 64-bit range"):
            validate_encounter_gold(encounters, enemies)

    def test_compiled_document_is_sorted_and_has_only_xp_columns(self):
        self.assertEqual(set(self.document), {"schema", "enemies"})
        self.assertEqual(self.document["schema"], 4)
        keys = [(row["playthrough"], row["id"]) for row in self.document["enemies"]]
        self.assertEqual(keys, sorted(keys))
        self.assertEqual(set(self.document["enemies"][0]), {"playthrough", "id", "xp_reward"})
        validate_ngplus(self.document, self.enemies)

    def test_sparse_enemy_ids_use_the_definition_across_playthroughs(self):
        ids = {1: 255, 2: 256}
        definitions = {**self.enemies, "enemies": [
            {**row, "id": ids.get(row["id"], row["id"])} for row in reversed(self.enemies["enemies"])
        ]}
        rows = [{**row, "敌人ID": str(ids.get(int(row["敌人ID"]), int(row["敌人ID"])))} for row in self.rows]
        document = parse_ngplus(csv_text(rows), "enemies/ngplus.csv", definitions)
        validate_ngplus(document, definitions)
        expected = {(row["playthrough"], ids[row["id"]]): {**row, "id": ids[row["id"]]}
                    for row in self.document["enemies"] if row["id"] in ids}
        actual = {(row["playthrough"], row["id"]): row for row in document["enemies"] if row["id"] in ids.values()}
        self.assertEqual(actual, expected)
        next(row for row in document["enemies"] if row["id"] == 256)["id"] = 254
        with self.assertRaisesRegex(ValueError, "unknown enemy"):
            validate_ngplus(document, definitions)

    def test_missing_row_is_rejected(self):
        document = copy.deepcopy(self.document)
        document["enemies"].pop(0)
        with self.assertRaisesRegex(ValueError, "playthrough 2 missing"):
            validate_ngplus(document, self.enemies)

    def test_duplicate_row_is_rejected(self):
        document = copy.deepcopy(self.document)
        document["enemies"].append(copy.deepcopy(document["enemies"][0]))
        with self.assertRaisesRegex(ValueError, "duplicate"):
            validate_ngplus(document, self.enemies)

    def test_playthrough_one_is_rejected(self):
        rows = copy.deepcopy(self.rows)
        rows[0]["周目"] = "1"
        with self.assertRaisesRegex(ValueError, r"2\.\.5"):
            self.parse(rows)

    def test_story_special_rewards_must_remain_zero(self):
        rows = copy.deepcopy(self.rows)
        row = next(row for row in rows if row["敌人ID"] == "28")
        row["经验"] = "1"
        with self.assertRaisesRegex(ValueError, "zero reward"):
            self.parse(rows)

    def test_same_stage_rewards_are_independent(self):
        rows = copy.deepcopy(self.rows)
        rows[0]["经验"] = "12345"
        changed = self.parse(rows)
        self.assertEqual(changed["enemies"][0]["xp_reward"], 12345)
        self.assertEqual(changed["enemies"][1:], self.document["enemies"][1:])

    def test_enemy_experience_has_its_own_unsigned_32_bit_boundary(self):
        rows = copy.deepcopy(self.rows)
        for amount in (65535, 65536, (1 << 32) - 1):
            rows[0]["经验"] = str(amount)
            self.assertEqual(self.parse(rows)["enemies"][0]["xp_reward"], amount)
        rows[0]["经验"] = str(1 << 32)
        with self.assertRaisesRegex(ValueError, "经验: expected integer"):
            self.parse(rows)

    def test_zero_regular_xp_is_rejected(self):
        rows = copy.deepcopy(self.rows)
        rows[0]["经验"] = "0"
        with self.assertRaisesRegex(ValueError, "经验"):
            self.parse(rows)

    def test_obsolete_table_is_rejected(self):
        document = copy.deepcopy(self.document)
        document["schema"] = 3
        with self.assertRaisesRegex(ValueError, "schema 4"):
            validate_ngplus(document, self.enemies)

    def test_unknown_enemy_is_rejected(self):
        rows = copy.deepcopy(self.rows)
        rows[0]["敌人ID"] = "9999"
        with self.assertRaisesRegex(ValueError, "unknown enemy"):
            self.parse(rows)

    def test_runtime_columns_are_exact(self):
        rows = copy.deepcopy(self.rows)
        with self.assertRaisesRegex(ValueError, "exactly the columns"):
            self.parse(rows, NGPLUS_FIELDS + ("备注",))


if __name__ == "__main__":
    unittest.main()
