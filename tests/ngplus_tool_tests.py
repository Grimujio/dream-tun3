import copy
import csv
import io
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from combat_compiler import NGPLUS_FIELDS, parse_ngplus, read_speed_roles, validate_ngplus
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
            pool = int(row["编队经验池"])
            share = int(row["经验"])
            self.assertEqual(target % 10, 0)
            if int(row["敌人ID"]) in special:
                self.assertEqual((pool, share, int(row["金币"])), (0, 0, 0))
            else:
                self.assertLessEqual(abs(pool - 4 * share), 3)

    def test_story_specials_receive_stats_without_reward_overrides(self):
        rows = {(row["playthrough"], row["id"]): row for row in self.document["enemies"]}
        for identity in (28, 29, 30, 129, 130):
            for playthrough in range(2, 6):
                row = rows[(playthrough, identity)]
                self.assertEqual(row["pool_xp"], 0)
                self.assertEqual(row["xp_reward"], 0)
                self.assertEqual(row["gold_reward"], 0)
                for name in ("hp", "attack", "defense", "speed"):
                    self.assertGreater(row[name], 0)

    def test_compiled_document_is_sorted_and_has_only_runtime_columns(self):
        self.assertEqual(set(self.document), {"schema", "enemies"})
        self.assertEqual(self.document["schema"], 2)
        keys = [(row["playthrough"], row["id"]) for row in self.document["enemies"]]
        self.assertEqual(keys, sorted(keys))
        self.assertEqual(set(self.document["enemies"][0]),
                         {"playthrough", "id", "hp", "attack", "defense", "intelligence", "speed",
                          "target_level", "pool_xp", "xp_reward", "gold_reward"})
        validate_ngplus(self.document, self.enemies)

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
        row["编队经验池"] = "1"
        with self.assertRaisesRegex(ValueError, "zero reward"):
            self.parse(rows)

    def test_out_of_range_stat_is_rejected(self):
        rows = copy.deepcopy(self.rows)
        rows[0]["HP"] = "0"
        with self.assertRaisesRegex(ValueError, r"1\.\.4294967295"):
            self.parse(rows)

    def test_experience_must_match_the_formation_pool(self):
        rows = copy.deepcopy(self.rows)
        rows[0]["经验"] = "1"
        with self.assertRaisesRegex(ValueError, "one quarter"):
            self.parse(rows)

    def test_stage_pool_must_be_consistent(self):
        rows = copy.deepcopy(self.rows)
        rows[0]["编队经验池"] = str(int(rows[0]["编队经验池"]) + 1)
        with self.assertRaisesRegex(ValueError, "inconsistent pool"):
            self.parse(rows)

    def test_target_level_must_advance_by_fifty(self):
        document = copy.deepcopy(self.document)
        for row in document["enemies"]:
            if row["id"] == 1 and row["playthrough"] == 3:
                row["target_level"] = 140
                row["pool_xp"] = 122280
                row["xp_reward"] = 30570
        with self.assertRaisesRegex(ValueError, "advance by 50"):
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
