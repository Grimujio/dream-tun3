"""Export the redesigned hero growth as reviewable UTF-8 CSV files."""

import csv
import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
REPORT = ROOT / "build/report-boss-growth"
OUTPUT = ROOT / "outputs/01a1e1c9-5a4c-7f83-b484-64d63f271900"
ATTRS = (("max_hp", "HP"), ("max_mp", "MP"), ("strength", "力量"),
         ("defense", "防御"), ("intelligence", "智力"), ("speed", "速度"))
SLUGS = ("liubei", "guanyu", "zhangfei", "kongming", "zhaoyun", "machao", "huangzhong", "jiangwei")


def write_csv(path: Path, headers: list[str], rows: list[list]) -> None:
    with path.open("w", encoding="utf-8-sig", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(headers)
        writer.writerows(rows)


def main() -> None:
    baseline = json.loads((REPORT / "data.json").read_text(encoding="utf-8"))
    updated = json.loads((REPORT / "redesign-data.json").read_text(encoding="utf-8"))
    design = json.loads((ROOT / "analysis/character-growth-design-2026-11-16.json").read_text(encoding="utf-8"))
    OUTPUT.mkdir(parents=True, exist_ok=True)

    summary_headers = ["角色", "定位", "初始等级"]
    for _, label in ATTRS:
        summary_headers += [f"原99级{label}", f"新99级{label}", f"变化{label}"]
    summary_rows = []
    for slug, old, new in zip(SLUGS, baseline["heroes"], updated["heroes"], strict=True):
        row = [new["name"], design["characters"][slug]["role"], new["initial_level"]]
        for attr, _ in ATTRS:
            before, after = old[f"level99_{attr}"], new[f"level99_{attr}"]
            row.extend((before, after, after - before))
        summary_rows.append(row)
    write_csv(OUTPUT / "主角成长方案_99级对照.csv", summary_headers, summary_rows)

    detail_headers = ["角色", "等级", "从初始等级累计经验", "升下一级经验"]
    detail_headers += [label for _, label in ATTRS]
    detail_headers += [f"本级{label}增量" for _, label in ATTRS]
    detail_rows = []
    for entry in updated["growth"]:
        detail_rows.append([entry["name"], entry["level"], entry["earned_xp_from_initial"], entry["xp_to_next"] or ""]
                           + [entry[attr] for attr, _ in ATTRS]
                           + [entry[f"gain_{attr}"] for attr, _ in ATTRS])
    write_csv(OUTPUT / "主角成长方案_逐级.csv", detail_headers, detail_rows)
    print(f"8 characters, {len(detail_rows)} level rows, 2 CSV files")


if __name__ == "__main__":
    main()
