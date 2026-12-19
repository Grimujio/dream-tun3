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
from enemy_speed_anchor import SpeedAnchor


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
        cls.rules = json.loads((source / "combat" / "rules.json").read_text(encoding="utf-8"))
        cls.anchor = SpeedAnchor(source)
        cls.roles = read_speed_roles(source)
        cls.text = (source / "enemies" / "ngplus.csv").read_text(encoding="utf-8-sig")
        cls.rows = list(csv.DictReader(io.StringIO(cls.text)))
        cls.document = parse_ngplus(cls.text, "enemies/ngplus.csv", cls.enemies, cls.anchor, cls.roles)

    def parse(self, rows, fields=NGPLUS_FIELDS):
        return parse_ngplus(csv_text(rows, fields), "enemies/ngplus.csv", self.enemies, self.anchor, self.roles)

    def test_wide_gold_rewards_survive_the_playthrough_csv(self):
        gold = (1 << 64) - 1
        definitions = copy.deepcopy(self.enemies)
        next(row for row in definitions["enemies"] if row["id"] == 1)["gold_reward"] = gold
        rows = [{**row, "金币": str(gold)} if row["敌人ID"] == "1" else row for row in self.rows]
        document = parse_ngplus(csv_text(rows), "enemies/ngplus.csv", definitions, self.anchor, self.roles)
        rewards = [row["gold_reward"] for row in document["enemies"] if row["id"] == 1]
        self.assertEqual(rewards, [gold] * 4)
        next(row for row in rows if row["敌人ID"] == "1")["金币"] = str(gold + 1)
        with self.assertRaisesRegex(ValueError, "金币: expected integer"):
            parse_ngplus(csv_text(rows), "enemies/ngplus.csv", definitions, self.anchor, self.roles)

    def test_formation_gold_sum_counts_each_enemy_instance(self):
        encounters = {"encounters": [{"id": 700, "formations": [
            {"choice": 1, "members": [{"enemy": 255}, {"enemy": 255}, {"enemy": 256}]}
        ]}]}
        enemies = {255: {"gold_reward": (1 << 63) - 1}, 256: {"gold_reward": 1}}
        validate_encounter_gold(encounters, enemies)
        enemies[256]["gold_reward"] = 2
        with self.assertRaisesRegex(ValueError, "700/formations/1: total gold reward exceeds 64-bit range"):
            validate_encounter_gold(encounters, enemies)

    def test_compiled_document_is_sorted_and_has_only_runtime_columns(self):
        self.assertEqual(set(self.document), {"schema", "enemies"})
        self.assertEqual(self.document["schema"], 3)
        keys = [(row["playthrough"], row["id"]) for row in self.document["enemies"]]
        self.assertEqual(keys, sorted(keys))
        self.assertEqual(set(self.document["enemies"][0]),
                         {"playthrough", "id", "hp", "attack", "defense", "magic_defense", "intelligence", "speed",
                          "target_level", "xp_reward", "gold_reward"})
        validate_ngplus(self.document, self.enemies)

    def test_sparse_enemy_ids_use_the_definition_across_playthroughs(self):
        ids = {1: 255, 2: 256}
        definitions = {**self.enemies, "enemies": [
            {**row, "id": ids.get(row["id"], row["id"])} for row in reversed(self.enemies["enemies"])
        ]}
        rows = [{**row, "敌人ID": str(ids.get(int(row["敌人ID"]), int(row["敌人ID"])))} for row in self.rows]
        document = parse_ngplus(csv_text(rows), "enemies/ngplus.csv", definitions, self.anchor, self.roles)
        validate_ngplus(document, definitions)
        expected = {(row["playthrough"], ids[row["id"]]): {**row, "id": ids[row["id"]]}
                    for row in self.document["enemies"] if row["id"] in ids}
        actual = {(row["playthrough"], row["id"]): row for row in document["enemies"] if row["id"] in ids.values()}
        self.assertEqual(actual, expected)
        next(row for row in document["enemies"] if row["id"] == 256)["id"] = 254
        with self.assertRaisesRegex(ValueError, "unknown enemy"):
            validate_ngplus(document, definitions)

    def test_speed_follows_the_recommended_level_anchor(self):
        roles = {(int(row["周目"]), int(row["敌人ID"])): row["速度定位"] for row in self.rows}
        for row in self.document["enemies"]:
            role = roles[(row["playthrough"], row["id"])]
            multiplier = (self.roles["roles"][role]
                          * self.roles["playthrough_multipliers"][str(row["playthrough"])])
            multiplier = min(self.roles["max_multiplier"], max(self.roles["min_multiplier"], multiplier))
            self.assertEqual(row["speed"], self.anchor.multiplier_speed(multiplier, row["target_level"]))

    def test_roles_keep_their_own_pace_against_the_party_average(self):
        roles = {(int(row["周目"]), int(row["敌人ID"])): row["速度定位"] for row in self.rows}
        for row in self.document["enemies"]:
            role = roles[(row["playthrough"], row["id"])]
            average = self.anchor.party_average(row["target_level"])
            multiplier = (self.roles["roles"][role]
                          * self.roles["playthrough_multipliers"][str(row["playthrough"])])
            self.assertAlmostEqual(row["speed"] / average, multiplier, delta=0.01)

    def test_unknown_speed_role_is_rejected(self):
        rows = copy.deepcopy(self.rows)
        rows[0]["速度定位"] = "swift"
        with self.assertRaisesRegex(ValueError, "unknown role"):
            self.parse(rows)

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

    def test_out_of_range_stat_is_rejected(self):
        rows = copy.deepcopy(self.rows)
        rows[0]["HP"] = "0"
        with self.assertRaisesRegex(ValueError, r"1\.\.4294967295"):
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

    def test_zero_regular_xp_and_changed_gold_are_rejected(self):
        rows = copy.deepcopy(self.rows)
        rows[0]["经验"] = "0"
        with self.assertRaisesRegex(ValueError, "经验"):
            self.parse(rows)
        document = copy.deepcopy(self.document)
        document["enemies"][0]["gold_reward"] += 1
        with self.assertRaisesRegex(ValueError, "playthrough-one gold"):
            validate_ngplus(document, self.enemies)

    def test_obsolete_table_is_rejected(self):
        document = copy.deepcopy(self.document)
        document["schema"] = 2
        with self.assertRaisesRegex(ValueError, "schema 3"):
            validate_ngplus(document, self.enemies)

    def test_target_levels_follow_the_declared_increasing_values(self):
        document = copy.deepcopy(self.document)
        changes = {2: 89, 3: 101, 4: 270, 5: 271}
        rows = [row for row in document["enemies"] if row["id"] == 1]
        for row in rows:
            row["target_level"] = changes[row["playthrough"]]
        validate_ngplus(document, self.enemies)
        rows[-1]["target_level"] = 270
        with self.assertRaisesRegex(ValueError, "target level must increase"):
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
