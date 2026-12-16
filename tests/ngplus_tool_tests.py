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

    def test_production_table_covers_every_enemy(self):
        expected = {row["id"] for row in self.enemies["enemies"] if row["category"] != "story_special"}
        special = {row["id"] for row in self.enemies["enemies"] if row["category"] == "story_special"}
        self.assertEqual(len(expected), 137)
        self.assertEqual(len(special), 5)
        self.assertEqual(len(self.rows), 4 * (len(expected) + len(special)))
        for playthrough in range(2, 6):
            ids = {int(row["敌人ID"]) for row in self.rows if int(row["周目"]) == playthrough}
            self.assertEqual(ids, expected | special)
        for row in self.rows:
            self.assertLessEqual(1, int(row["HP"]))
            self.assertLessEqual(1, int(row["攻击"]))
            self.assertLessEqual(1, int(row["防御"]))
            self.assertGreaterEqual(int(row["智力"]), 0)
            self.assertIn(row["速度定位"], self.roles["roles"])
            target = int(row["目标等级"])
            reward = int(row["经验"])
            self.assertEqual(target % 10, 0)
            if int(row["敌人ID"]) in special:
                self.assertEqual((reward, int(row["金币"])), (0, 0))
            else:
                self.assertGreater(reward, 0)

    def test_story_specials_receive_stats_without_reward_overrides(self):
        rows = {(row["playthrough"], row["id"]): row for row in self.document["enemies"]}
        for identity in (28, 29, 30, 129, 130):
            for playthrough in range(2, 6):
                row = rows[(playthrough, identity)]
                self.assertEqual(row["xp_reward"], 0)
                self.assertEqual(row["gold_reward"], 0)
                for name in ("hp", "attack", "defense", "magic_defense", "speed"):
                    self.assertGreater(row[name], 0)
                self.assertEqual(row["magic_defense"], 200000)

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

    def test_target_levels_advance_by_fifty_per_playthrough(self):
        levels = {}
        for row in self.document["enemies"]:
            levels.setdefault(row["id"], {})[row["playthrough"]] = row["target_level"]
        for identity, by_cycle in levels.items():
            self.assertEqual(sorted(by_cycle), [2, 3, 4, 5])
            for cycle in range(3, 6):
                self.assertEqual(by_cycle[cycle] - by_cycle[cycle - 1], 50)
                self.assertEqual(by_cycle[cycle] % 10, 0)

    def test_taodong_bosses_sit_between_zhang_jiao_and_yuan_shu(self):
        rows = {(row["playthrough"], row["id"]): row for row in self.document["enemies"]}
        # Speed follows the recommended level anchor, not the stat interpolation.
        stats = ("hp", "attack", "defense", "intelligence")
        for playthrough in range(2, 6):
            zhang_jiao = rows[(playthrough, 6)]
            yuan_shu = rows[(playthrough, 23)]
            bounds = {name: sorted((zhang_jiao[name], yuan_shu[name])) for name in stats}
            for identity in (139, 140, 141, 142):
                boss = rows[(playthrough, identity)]
                # The sparring boss has no spells, so intelligence does not affect its strength.
                checked = ("hp", "attack", "defense") if identity == 139 else stats
                for name in checked:
                    self.assertGreaterEqual(boss[name], bounds[name][0])
                    self.assertLessEqual(boss[name], bounds[name][1])
            spar = rows[(playthrough, 139)]
            huaxiong = rows[(playthrough, 140)]
            for name in ("hp", "attack", "defense"):
                self.assertLessEqual(spar[name], huaxiong[name])
            for weaker, stronger in ((140, 141), (141, 142)):
                for name in ("hp", "attack", "defense"):
                    self.assertLessEqual(rows[(playthrough, weaker)][name], rows[(playthrough, stronger)][name])

    def test_week_one_taodong_bosses_follow_the_same_gradient(self):
        rows = {row["id"]: row for row in self.enemies["enemies"]}
        zhang_jiao = rows[6]
        yuan_shu = rows[23]
        stats = ("hp", "attack", "defense", "intelligence", "speed_tier")
        expected = {
            139: (240, 48, 22, 20, 90),
            140: (320, 54, 26, 24, 90),
            141: (420, 62, 30, 28, 90),
            142: (520, 70, 34, 32, 90),
        }
        for identity, values in expected.items():
            self.assertEqual(tuple(rows[identity][name] for name in stats), values)
        for identity in (139, 140, 141, 142):
            for name in stats:
                self.assertGreaterEqual(rows[identity][name], min(zhang_jiao[name], yuan_shu[name]))
                self.assertLessEqual(rows[identity][name], max(zhang_jiao[name], yuan_shu[name]))
        for weaker, stronger in ((139, 140), (140, 141), (141, 142)):
            for name in ("hp", "attack", "defense"):
                self.assertLess(rows[weaker][name], rows[stronger][name])
            for name in ("intelligence", "speed_tier"):
                self.assertLessEqual(rows[weaker][name], rows[stronger][name])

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
        authored = [row["xp_reward"] for row in self.enemies["enemies"]]
        compiled = [row["xp_reward"] for row in self.document["enemies"]]
        self.assertEqual(len(authored) + len(compiled), 710)
        self.assertEqual(sum(value > 65535 for value in authored + compiled), 304)
        rows = copy.deepcopy(self.rows)
        for amount in (65535, 65536, (1 << 32) - 1):
            rows[0]["经验"] = str(amount)
            self.assertEqual(self.parse(rows)["enemies"][0]["xp_reward"], amount)
        rows[0]["经验"] = str(1 << 32)
        with self.assertRaisesRegex(ValueError, "经验: expected integer"):
            self.parse(rows)

    def test_fixed_rewards_track_strength_and_progression(self):
        rewards = {(row["playthrough"], row["id"]): row["xp_reward"] for row in self.document["enemies"]}
        for enemy in self.enemies["enemies"]:
            if enemy["category"] == "story_special":
                continue
            values = [rewards[cycle, enemy["id"]] for cycle in range(2, 6)]
            self.assertTrue(all(a < b for a, b in zip(values, values[1:])), enemy["id"])
        for cycle in range(2, 6):
            # Same stage and speed. The eagle has less HP than the tiger, and
            # the rebel also has more attack and defense than the tiger.
            self.assertLess(rewards[cycle, 3], rewards[cycle, 2])
            self.assertLess(rewards[cycle, 2], rewards[cycle, 1])
            self.assertGreater(rewards[cycle, 126], rewards[cycle, 125])

    def test_four_survivor_experience_budget(self):
        def load(relative):
            return json.loads((ROOT / "editable_assets" / relative).read_text(encoding="utf-8"))

        requirements = load("characters/experience.json")["requirements"]
        encounters = load("encounters/encounters.json")
        formations = {entry["id"]: entry["formations"] for entry in encounters["encounters"]}
        bosses = {enemy["id"] for enemy in self.enemies["enemies"] if enemy["category"] == "boss"}
        boss_fights = [f for group in formations.values() for f in group if any(m["enemy"] in bosses for m in f["members"])]
        # Approximate exploration by weighting maps by placed field encounters.
        # This is a balance sample, not a required fight count for the player.
        maps = load("documents/json/field.json")["maps"]
        placements = [(len(row["objects"]), formations[encounters["map_encounters"][name]])
                      for name, row in maps.items() if row["objects"]]
        count = sum(n for n, _ in placements)
        for cycle in range(2, 6):
            rewards = {row["id"]: row["xp_reward"] for row in self.document["enemies"] if row["playthrough"] == cycle}

            def share(formation):
                return sum(rewards[m["enemy"]] for m in formation["members"]) // 4

            boss_xp = sum(map(share, boss_fights))
            field_xp = sum(n * sum(map(share, group)) / len(group) for n, group in placements) / count
            start = 70 + (cycle - 2) * 50
            budget = sum(requirements[start - 1:start - 1 + 50])
            with self.subTest(cycle=cycle):
                self.assertAlmostEqual(boss_xp / budget, 0.5, delta=0.05)
                self.assertAlmostEqual((boss_xp + 110 * field_xp) / budget, 1.0, delta=0.08)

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
