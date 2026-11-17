"""Check the authored character curves against the published baseline."""

import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
REPORT = ROOT / "build/report-boss-growth"
ATTRS = ("max_hp", "max_mp", "strength", "defense", "intelligence", "speed")
SLUGS = ("liubei", "guanyu", "zhangfei", "kongming", "zhaoyun", "machao", "huangzhong", "jiangwei")


def main() -> None:
    old = json.loads((REPORT / "data.json").read_text(encoding="utf-8"))
    new = json.loads((REPORT / "redesign-data.json").read_text(encoding="utf-8"))
    plan = json.loads((ROOT / "analysis/character-growth-design-2026-11-16.json").read_text(encoding="utf-8"))
    assert len(new["heroes"]) == 8 and len(new["growth"]) == 637
    old_rows = {(r["id"], r["level"]): r for r in old["growth"]}
    new_rows = {(r["id"], r["level"]): r for r in new["growth"]}
    for slug, current, proposed in zip(SLUGS, old["heroes"], new["heroes"], strict=True):
        assert current["id"] == proposed["id"]
        assert current["initial_level"] == proposed["initial_level"]
        assert current["xp_to_99_from_initial"] == proposed["xp_to_99_from_initial"]
        pivot = plan["characters"][slug]["pivot"]
        for attr in ATTRS:
            assert current[f"initial_{attr}"] == proposed[f"initial_{attr}"]
            assert proposed[f"level99_{attr}"] == plan["characters"][slug]["target"][attr]
        for level in range(proposed["initial_level"], 100):
            original = old_rows[current["id"], level]
            changed = new_rows[proposed["id"], level]
            assert original["xp_to_next"] == changed["xp_to_next"]
            assert original["earned_xp_from_initial"] == changed["earned_xp_from_initial"]
            for attr in ATTRS:
                if level <= pivot:
                    assert original[attr] == changed[attr]
                if level > proposed["initial_level"]:
                    previous = new_rows[proposed["id"], level - 1]
                    assert changed[attr] - previous[attr] == changed[f"gain_{attr}"] >= 0
                    assert changed[attr] <= 1250
        old_total = sum(current[f"level99_{attr}"] for attr in ATTRS)
        new_total = sum(proposed[f"level99_{attr}"] for attr in ATTRS)
        assert abs(new_total - old_total) <= old_total * 0.05
    by_name = {h["name"]: h for h in new["heroes"]}
    assert by_name["诸葛亮"]["level99_intelligence"] == max(h["level99_intelligence"] for h in new["heroes"])
    assert by_name["张飞"]["level99_strength"] == max(h["level99_strength"] for h in new["heroes"])
    assert by_name["赵云"]["level99_speed"] == max(h["level99_speed"] for h in new["heroes"])
    assert by_name["黄忠"]["level99_strength"] > by_name["诸葛亮"]["level99_strength"]
    print("8 characters, 637 levels: initial stats, XP, pivots, targets, monotonic gains and roles OK")


if __name__ == "__main__":
    main()
