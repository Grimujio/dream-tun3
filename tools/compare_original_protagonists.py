"""Compare the seven original protagonists against the current definitions."""
from __future__ import annotations

import argparse
import hashlib
import json
import struct
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
EXPECTED_SHA256 = "bec5c182a166cd7862e9e2fbacf75d5115a6cd8cbd4d308a84e2e02c0746f6a9"
RECORDS = [0x36BE, 0x370E, 0x375E, 0x37AE, 0x37FE, 0x384E, 0x389E]
DESCRIPTORS = [0x1612F6, 0x16135E, 0x16135E, 0x16132A, 0x16132A, 0x16132A, 0x161392]
KEYS = ["liubei", "guanyu", "zhangfei", "kongming", "zhaoyun", "machao", "huangzhong"]
NAMES = ["刘备", "关羽", "张飞", "诸葛亮", "赵云", "马超", "黄忠"]
ATTRIBUTES = ["max_hp", "max_mp", "strength", "defense", "intelligence", "speed"]


def u8(data: bytes, at: int) -> int:
    return data[at]


def u16(data: bytes, at: int) -> int:
    return struct.unpack_from(">H", data, at)[0]


def u32(data: bytes, at: int) -> int:
    return struct.unpack_from(">I", data, at)[0]


def decode_initial(data: bytes, at: int) -> dict:
    return {
        "intelligence": u16(data, at + 2),
        "speed": u16(data, at + 4),
        "level": u16(data, at + 6),
        "experience": u32(data, at + 8),
        "hp": u16(data, at + 12),
        "max_hp": u16(data, at + 14),
        "mp": u16(data, at + 16),
        "max_mp": u16(data, at + 18),
        "strength": u16(data, at + 20),
        "defense": u16(data, at + 22),
        "experience_remaining": u16(data, at + 24),
        "tactics": list(data[at + 30:at + 60]),
        "equipment": [u16(data, at + 64 + index * 2) for index in range(6)],
    }


def decode_growth(data: bytes, descriptor: int) -> list[dict]:
    rows: list[dict] = []
    for level in range(1, 100):
        row: dict = {"level": level}
        for index, attribute in enumerate(ATTRIBUTES):
            gains = u32(data, descriptor + index * 8)
            thresholds = u32(data, descriptor + index * 8 + 4)
            band = 0
            while u8(data, thresholds + band) < level:
                band += 1
            row[attribute] = u8(data, gains + band)
        xp_table = u32(data, descriptor + 0x30)
        row["experience_required"] = u16(data, xp_table + level * 2)
        rows.append(row)
    return rows


def current_projection(initial: dict) -> dict:
    keys = [
        "intelligence", "speed", "level", "experience", "hp", "max_hp",
        "mp", "max_mp", "strength", "defense", "experience_remaining",
        "tactics", "equipment",
    ]
    return {key: initial[key] for key in keys}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=ROOT / "吞食天地3.bin")
    parser.add_argument("--output", type=Path, default=ROOT / "build/original-vs-current-protagonists.json")
    args = parser.parse_args()

    rom = args.source.read_bytes()
    if len(rom) != 0x200000 or hashlib.sha256(rom).hexdigest() != EXPECTED_SHA256:
        raise ValueError("Source is not the confirmed original BIN")

    characters = []
    for key, name, record_at, descriptor_at in zip(KEYS, NAMES, RECORDS, DESCRIPTORS):
        current = json.loads((ROOT / "editable_assets/characters" / f"{key}.json").read_text(encoding="utf-8"))
        original_initial = decode_initial(rom, record_at)
        current_initial = current_projection(current["initial"])
        original_growth = decode_growth(rom, descriptor_at)
        growth_diffs = []
        for original, current_row in zip(original_growth, current["growth"]):
            diff = {}
            for attribute in ATTRIBUTES:
                if original[attribute] != current_row["gains"][attribute]:
                    diff[attribute] = {
                        "original": original[attribute],
                        "current": current_row["gains"][attribute],
                    }
            if original["experience_required"] != current_row["experience_required"]:
                diff["experience_required"] = {
                    "original": original["experience_required"],
                    "current": current_row["experience_required"],
                }
            if diff:
                growth_diffs.append({"level": original["level"], "diff": diff})
        initial_diff = {
            key: {"original": value, "current": current_initial[key]}
            for key, value in original_initial.items()
            if current_initial[key] != value
        }
        characters.append({
            "key": key,
            "name": name,
            "record_offset": record_at,
            "growth_descriptor": descriptor_at,
            "level1_original": original_initial,
            "level1_current": current_initial,
            "initial_diff": initial_diff,
            "growth_mismatch_level_count": len(growth_diffs),
            "growth_mismatches": growth_diffs,
        })

    report = {
        "schema": 1,
        "source": {"sha256": EXPECTED_SHA256, "size": len(rom)},
        "characters": characters,
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({
        "output": str(args.output),
        "characters": len(characters),
        "growth_mismatch_levels": {item["key"]: item["growth_mismatch_level_count"] for item in characters},
    }, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
