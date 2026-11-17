"""Apply the authored character growth targets to editable character definitions."""

import argparse
import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
ATTRIBUTES = ("max_hp", "max_mp", "strength", "defense", "intelligence", "speed")


def rounded_cumulative(delta: int, step: int, total: int, exponent: float) -> int:
    return int(delta * (step / total) ** exponent + 0.5)


def designed_growth(source: dict, plan: dict, early: set[str], late: set[str]) -> tuple[list[dict], dict]:
    initial = source["initial"]
    initial_level = initial["level"]
    pivot = plan["pivot"]
    if not initial_level <= pivot < 99:
        raise ValueError("Pivot must be between the initial level and level 98")
    rows = source["growth"]
    if len(rows) != 99 or any(row["level"] != index for index, row in enumerate(rows, 1)):
        raise ValueError("Expected one growth row for every level 1..99")
    state = {attribute: initial[attribute] for attribute in ATTRIBUTES}
    for level in range(initial_level + 1, pivot + 1):
        for attribute in ATTRIBUTES:
            state[attribute] += rows[level - 1]["gains"][attribute]
    pivot_state = state.copy()
    total = 99 - pivot
    for attribute in ATTRIBUTES:
        target = plan["target"][attribute]
        if target < pivot_state[attribute]:
            raise ValueError(f"Target below pivot for {source['name']} {attribute}")
        delta = target - pivot_state[attribute]
        exponent = 0.94 if attribute in early else 1.06 if attribute in late else 1.0
        previous = 0
        for step in range(1, total + 1):
            cumulative = rounded_cumulative(delta, step, total, exponent)
            gain = cumulative - previous
            if gain < 0 or gain > (24 if attribute in ("max_hp", "max_mp") else 16):
                raise ValueError(f"Out-of-range gain for {source['name']} {attribute} at step {step}")
            rows[pivot + step - 1]["gains"][attribute] = gain
            previous = cumulative
        if previous != delta:
            raise ValueError("Curve did not reach its target")
    return rows, pivot_state


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--apply", action="store_true")
    args = parser.parse_args()
    design = json.loads((ROOT / "analysis/character-growth-design-2026-11-16.json").read_text(encoding="utf-8"))
    results = []
    for slug, plan in design["characters"].items():
        path = ROOT / "editable_assets/characters" / f"{slug}.json"
        source = json.loads(path.read_text(encoding="utf-8"))
        original_initial = json.dumps(source["initial"], sort_keys=True, ensure_ascii=False)
        original_xp = [row["experience_required"] for row in source["growth"]]
        rows, pivot_state = designed_growth(
            source, plan, set(design["early_bias"].get(slug, [])), set(design["late_bias"].get(slug, []))
        )
        if json.dumps(source["initial"], sort_keys=True, ensure_ascii=False) != original_initial or [row["experience_required"] for row in rows] != original_xp:
            raise ValueError("Initial attributes or experience requirements changed")
        if args.apply:
            path.write_bytes((json.dumps(source, ensure_ascii=False, indent=2) + "\n").encode("utf-8"))
        results.append({"character": source["name"], "pivot": plan["pivot"], "pivot_stats": pivot_state, "level99": plan["target"]})
    print(json.dumps(results, ensure_ascii=False))


if __name__ == "__main__":
    main()
