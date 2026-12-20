"""One-time migration script from static enemy tables to EnemyGrowthCurve schema."""
import csv
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ENEMIES_PATH = ROOT / "editable_assets" / "enemies" / "enemies.json"
NGPLUS_PATH = ROOT / "editable_assets" / "enemies" / "ngplus.csv"

CURVES = {
    "hp": (10, 350, 8300, 125),
    "attack": (8, 40, 125, 65),
    "defense": (4, 14, 90, 75),
    "mdef_ref": (10, 12, 102, 75),
    "intelligence": (10, 25, 95, 75),
}

ROLE_MULTS = {
    "mob": {"hp": 75, "attack": 680, "defense": 650, "intelligence": 750},
    "elite": {"hp": 150, "attack": 800, "defense": 780, "intelligence": 850},
    "boss": {"hp": 1000, "attack": 1000, "defense": 1000, "intelligence": 1000},
}

MDEF_TIERS = (
    ("C", 0.25),
    ("B", 0.50),
    ("A", 0.80),
    ("S", 1.10),
)


def eval_hill_curve(level, params):
    c, a10, b10, k = params
    lv = max(1, int(level))
    lv2 = lv * lv
    k2 = k * k
    denom = 10 * (lv2 + k2)
    linear = (a10 * lv) // 10
    hill = (b10 * lv * lv2) // denom
    return c + linear + hill


def nearest_mdef_tier(pt5_mdef, pt5_level):
    ref = eval_hill_curve(pt5_level, CURVES["mdef_ref"])
    ratio = pt5_mdef / max(1, ref)
    return min(MDEF_TIERS, key=lambda item: abs(ratio - item[1]))[0]


def fit_archetype(enemy, pt5_row, role):
    if role == "story_special":
        return None
    low, high = (900, 1100) if role == "mob" else (750, 1350)
    pt1_lv = max(1, int(enemy["level"]))
    pt5_lv = max(1, int(pt5_row["目标等级"]))
    mults = ROLE_MULTS[role]
    stat_pairs = (
        ("hp", int(enemy["hp"]), int(pt5_row["HP"])),
        ("attack", int(enemy["attack"]), int(pt5_row["攻击"])),
        ("defense", int(enemy["defense"]), int(pt5_row["防御"])),
        ("intelligence", int(enemy["intelligence"]), int(pt5_row["智力"])),
    )
    weights = {}
    for name, v1, v5 in stat_pairs:
        base1 = (eval_hill_curve(pt1_lv, CURVES[name]) * mults[name]) / 1000.0
        base5 = (eval_hill_curve(pt5_lv, CURVES[name]) * mults[name]) / 1000.0
        ratios = []
        if v1 > 0 and base1 > 0:
            ratios.append(v1 / base1)
        if v5 > 0 and base5 > 0:
            ratios.append(v5 / base5)
        if not ratios:
            weight = 1000
        else:
            avg_ratio = sum(ratios) / len(ratios)
            weight = max(low, min(high, int(round(avg_ratio * 1000.0))))
        weights[name] = weight
    if all(v == 1000 for v in weights.values()):
        return None
    return weights


def migrate():
    enemies_doc = json.loads(ENEMIES_PATH.read_text(encoding="utf-8"))
    if enemies_doc.get("schema") != 1:
        raise RuntimeError(f"Expected enemies.json schema 1, got {enemies_doc.get('schema')}")

    with NGPLUS_PATH.open("r", encoding="utf-8-sig", newline="") as handle:
        ngplus_rows = list(csv.DictReader(handle))

    by_enemy = {}
    for row in ngplus_rows:
        eid = int(row["敌人ID"])
        pt = int(row["周目"])
        by_enemy.setdefault(eid, {})[pt] = row

    migrated_enemies = []
    slim_ngplus = []
    for enemy in enemies_doc["enemies"]:
        eid = int(enemy["id"])
        pt_rows = by_enemy[eid]
        if sorted(pt_rows) != [2, 3, 4, 5]:
            raise RuntimeError(f"Enemy {eid} missing playthrough rows 2..5")

        category = enemy["category"]
        speed_role = pt_rows[2]["速度定位"].strip()
        if category == "story_special":
            role = "story_special"
        elif category == "boss":
            role = "boss"
        else:
            role = speed_role
            if role not in ("mob", "elite"):
                raise RuntimeError(f"Enemy {eid} unexpected speed role {role!r}")

        target_levels = [int(pt_rows[pt]["目标等级"]) for pt in (2, 3, 4, 5)]
        for i in range(1, 4):
            if target_levels[i] <= target_levels[i - 1]:
                raise RuntimeError(f"Enemy {eid} non-increasing target_levels {target_levels}")

        mdef_tier = "C" if role == "story_special" else nearest_mdef_tier(
            int(pt_rows[5]["仙防"]), target_levels[3]
        )
        archetype = fit_archetype(enemy, pt_rows[5], role)

        entry = {
            "id": eid,
            "effect_band": enemy["effect_band"],
            "role": role,
            "mdef_tier": mdef_tier,
            "level": enemy["level"],
            "target_levels": target_levels,
            "mp": enemy["mp"],
            "speed_tier": enemy["speed_tier"],
            "element": enemy["element"],
            "hit_rate": enemy["hit_rate"],
            "critical_rate": enemy["critical_rate"],
            "ai": enemy["ai"],
            "skills": enemy["skills"],
            "gold_reward": enemy["gold_reward"],
            "xp_reward": enemy["xp_reward"],
        }
        if archetype is not None:
            entry["archetype"] = archetype
        for optional_key in ("hard_hp_percent", "effect_immunities", "traits", "drops", "first_win"):
            if optional_key in enemy:
                entry[optional_key] = enemy[optional_key]
        migrated_enemies.append(entry)

        for pt in (2, 3, 4, 5):
            slim_ngplus.append({
                "周目": pt,
                "敌人ID": eid,
                "经验": int(pt_rows[pt]["经验"]),
            })

    slim_ngplus.sort(key=lambda r: (r["周目"], r["敌人ID"]))
    out_doc = {"schema": 2, "enemies": migrated_enemies}
    ENEMIES_PATH.write_text(json.dumps(out_doc, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")

    with NGPLUS_PATH.open("w", encoding="utf-8-sig", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=("周目", "敌人ID", "经验"), lineterminator="\n")
        writer.writeheader()
        writer.writerows(slim_ngplus)

    print(f"Migrated {len(migrated_enemies)} enemies and {len(slim_ngplus)} ngplus XP rows.")


if __name__ == "__main__":
    migrate()
