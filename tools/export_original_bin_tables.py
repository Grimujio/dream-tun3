"""Decode conservative semantic tables directly from the original BIN.

The only data input is the selected original ROM plus the REA/Rizin export
produced by export_original_bin_rea.py.  Current editable assets, compiled game
resources, and native decoded catalogs are deliberately not inputs.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import struct
import tempfile
from collections import defaultdict
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
ROM_SIZE = 0x200000
EXPECTED_SHA256 = "bec5c182a166cd7862e9e2fbacf75d5115a6cd8cbd4d308a84e2e02c0746f6a9"


def digest_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def write_json(path: Path, value: object) -> None:
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def be16(data: bytes, at: int) -> int:
    return struct.unpack_from(">H", data, at)[0]


def be32(data: bytes, at: int) -> int:
    return struct.unpack_from(">I", data, at)[0]


def signed8(value: int) -> int:
    return value - 256 if value & 0x80 else value


def decode_equipment_row(data: bytes, at: int, index: int) -> dict:
    raw = data[at:at + 12]
    return {
        "index": index,
        "offset": at,
        "raw_hex": raw.hex(),
        "attack": be16(data, at),
        "defense": be16(data, at + 2),
        "intelligence": data[at + 4],
        "speed": signed8(data[at + 5]),
        "compatibility": data[at + 11],
    }


def decode_word_rows(data: bytes, at: int, count: int, row_bytes: int = 2) -> dict:
    rows = []
    for index in range(count):
        offset = at + index * row_bytes
        raw = data[offset:offset + row_bytes]
        rows.append({
            "index": index,
            "offset": offset,
            "raw_hex": raw.hex(),
            "value": int.from_bytes(raw, "big", signed=False),
        })
    return {"rows": rows}


def decode_byte_rows(data: bytes, at: int, count: int) -> dict:
    rows = []
    for index in range(count):
        rows.append({
            "index": index,
            "offset": at + index,
            "raw_hex": f"{data[at + index]:02x}",
            "value": data[at + index],
        })
    return {"rows": rows}


def decode_stream_table(data: bytes, pointer_table: int, count: int, base: int) -> dict:
    rows = []
    for index in range(count):
        pointer_offset = pointer_table + index * 2
        relative = be16(data, pointer_offset)
        stream_offset = base + relative
        end = stream_offset
        while end < len(data) and data[end] != 0xff:
            end += 1
        if end >= len(data):
            raise ValueError(f"Unterminated stream at 0x{stream_offset:x}")
        raw = data[stream_offset:end + 1]
        page = 0
        glyphs = []
        for value in raw[:-1]:
            if 0xf0 <= value <= 0xfb:
                page = value - 0xf0
            else:
                glyphs.append(page * 256 + value)
        rows.append({
            "index": index,
            "pointer_offset": pointer_offset,
            "relative_offset": relative,
            "offset": stream_offset,
            "raw_hex": raw.hex(),
            "glyph_ids": glyphs,
        })
    return {"rows": rows}


def decode_pointer_stream_table(data: bytes, pointer_table: int, count: int) -> dict:
    rows = []
    for index in range(count):
        pointer_offset = pointer_table + index * 4
        stream_offset = be32(data, pointer_offset)
        end = stream_offset
        while end < len(data) and data[end] != 0xff:
            end += 1
        raw = data[stream_offset:end + 1]
        page = 0
        glyphs = []
        for value in raw[:-1]:
            if 0xf0 <= value <= 0xfb:
                page = value - 0xf0
            else:
                glyphs.append(page * 256 + value)
        rows.append({
            "index": index,
            "pointer_offset": pointer_offset,
            "offset": stream_offset,
            "raw_hex": raw.hex(),
            "glyph_ids": glyphs,
        })
    return {"rows": rows}


def decode_variable_formation_rows(data: bytes, start: int, count: int) -> dict:
    rows = []
    offset = start
    for index in range(count):
        record_count = be16(data, offset)
        if record_count > 4:
            raise ValueError(f"Impossible formation row count at 0x{offset:x}: {record_count}")
        length = 2 + record_count * 6
        raw = data[offset:offset + length]
        records = []
        for record_index in range(record_count):
            at = offset + 2 + record_index * 6
            records.append({
                "enemy_slot": be16(data, at),
                "x": be16(data, at + 2),
                "y": be16(data, at + 4),
            })
        rows.append({
            "index": index,
            "offset": offset,
            "record_count": record_count,
            "rows": records,
            "raw_hex": raw.hex(),
        })
        offset += length
    return {"rows": rows, "decoded_end_offset": offset}


def decode_psg_commands(data: bytes, start: int, count: int) -> dict:
    rows = []
    for index in range(count):
        offset = start + index * 4
        word = be16(data, offset)
        extra = be16(data, offset + 2)
        if word & 0x8000:
            row = {"operation": "pcm", "code": word & 0xFF, "parameter": extra >> 8}
        else:
            row = {
                "operation": "psg",
                "voice": word >> 12,
                "priority": (word >> 8) & 15,
                "program": word & 0xFF,
            }
        rows.append({"index": index, "offset": offset, "raw_hex": data[offset:offset + 4].hex(), **row})
    return {"rows": rows}


def decode_psg_programs(data: bytes, pointer_table: int, count: int) -> dict:
    rows = []
    for index in range(count):
        pointer_offset = pointer_table + index * 4
        offset = be32(data, pointer_offset)
        instructions = []
        at = offset
        for _ in range(10000):
            code = data[at]
            at += 1
            if code == 0x80:
                instructions.append({"op": "end"})
                break
            if code == 0x81:
                instructions.append({"op": "volume", "value": data[at]})
                at += 1
            elif code == 0x82:
                instructions.append({
                    "op": "sound",
                    "reserved": data[at],
                    "command": be16(data, at + 1),
                })
                at += 3
            elif code == 0x7F:
                instructions.append({"op": "rest"})
            elif code < 0x7F:
                instructions.append({"op": "write", "first": code, "second": data[at]})
                at += 1
            else:
                raise ValueError(f"Unknown PSG opcode 0x{code:02x} at 0x{at - 1:x}")
        else:
            raise ValueError(f"Unterminated PSG program {index}")
        rows.append({
            "index": index,
            "pointer_offset": pointer_offset,
            "offset": offset,
            "source_bytes": at - offset,
            "raw_hex": data[offset:at].hex(),
            "instructions": instructions,
        })
    return {"rows": rows}


def decode_pcm_descriptors(data: bytes) -> dict:
    driver_size = be16(data, 0x1E3B00) + 1
    driver_start = 0x1E3B02
    driver = data[driver_start:driver_start + driver_size]
    rows = []
    for index in range(127):
        descriptor_offset = driver_start + 0x157 + index * 8
        address, length, low, high, delay, next_code = struct.unpack_from(
            "<HHBBBB", data, descriptor_offset
        )
        bank = ((high << 1) | (low & 1)) & 511
        if address < 0x8000:
            sample_offset = driver_start + address
            source_kind = "z80_initial_ram"
        else:
            sample_offset = bank * 32768 + (address & 32767)
            source_kind = "rom_sample"
        sample = data[sample_offset:sample_offset + length]
        rows.append({
            "id": index + 1,
            "descriptor_offset": descriptor_offset,
            "address": address,
            "bank": bank,
            "length": length,
            "delay": delay,
            "next_code": next_code,
            "source_kind": source_kind,
            "sample_offset": sample_offset,
            "sample_sha256": digest_bytes(sample),
        })
    return {
        "driver_offset": driver_start,
        "driver_length": driver_size,
        "driver_raw_hex": driver.hex(),
        "rows": rows,
    }


def decode_absolute_pointer_table(data: bytes, start: int, count: int) -> dict:
    rows = []
    for index in range(count):
        offset = start + index * 4
        rows.append({"index": index, "offset": offset, "value": be32(data, offset)})
    return {"rows": rows}


def decode_raw_bank(data: bytes, start: int, length: int) -> dict:
    return {"rows": [{"index": 0, "offset": start, "raw_hex": data[start:start + length].hex()}]}


def weapon_row_offset(index: int) -> int:
    selector = ((index & 0xFF00) | ((index - 49) & 0xFF)) & 0xFFFF
    return 0x189168 + selector * 12


def decode_zhang_fei_flare(data: bytes) -> dict:
    actor_id = 3
    clip_offset = be32(data, 0x16F500 + (actor_id - 1) * 4)
    clip = data[clip_offset:clip_offset + 19]
    if clip[6] != 0xFD or clip[14] != 0xFC or clip[18] != 0xF9:
        raise ValueError("Unexpected Zhang Fei flare sequence")

    def frame(at):
        return [be16(clip, at), clip[at + 2]]

    frames = [frame(0), frame(3), *([frame(8), frame(11)] * clip[7]), frame(15)]
    return {"rows": [{
        "battle_actor_id": actor_id,
        "clip_rom_offset": clip_offset,
        "actor_bank_rom_offset": be32(data, 0x187192 + (actor_id - 1) * 4),
        "clip_raw_hex": clip.hex(),
        "frames": frames,
        "hold_last_pose": True,
        "approach_steps": data[0x10382D],
        "caster_wait_after_palette_ticks": data[0x16F345],
    }]}


TABLE_DECODERS = {
    "shop_catalogs": lambda r: {
        "rows": [
            {
                "shop_id": shop,
                "offset": 0x11644 + shop * 98,
                "count": be16(r, 0x11644 + shop * 98),
                "item_ids": [
                    be16(r, 0x11644 + shop * 98 + 2 + item * 2)
                    for item in range(be16(r, 0x11644 + shop * 98))
                ],
                "raw_hex": r[0x11644 + shop * 98:0x11644 + (shop + 1) * 98].hex(),
            }
            for shop in range(18)
        ]
    },
    "item_prices": lambda r: decode_word_rows(r, 0x11D28, 353),
    "item_types": lambda r: decode_byte_rows(r, 0x11FEA, 512),
    "field_equipment_rows": lambda r: {
        "rows": [decode_equipment_row(r, 0x121EA + index * 12, index) for index in range(369)]
    },
    "battle_equipment_rows": lambda r: {
        "rows": [decode_equipment_row(r, 0x188F1C + index * 12, index) for index in range(369)]
    },
    "weapon_attack_rows": lambda r: {
        "rows": [decode_equipment_row(r, weapon_row_offset(index), index) for index in range(369)]
    },
    "skill_equipment_rows": lambda r: {
        "rows": [decode_equipment_row(r, 0x189168 + ((index - 49) * 12 + 32768) % 65536, index) for index in range(369)]
    },
    "enemy_xp_rewards": lambda r: decode_word_rows(r, 0x121774, 138),
    "enemy_gold_rewards": lambda r: decode_word_rows(r, 0x12165C, 138),
    "enemy_max_mp": lambda r: decode_word_rows(r, 0x121544, 138),
    "enemy_sprite_widths": lambda r: decode_byte_rows(r, 0x12105B, 138),
    "enemy_sprite_heights": lambda r: decode_byte_rows(r, 0x1210E7, 138),
    "enemy_levels": lambda r: decode_byte_rows(r, 0x12139F, 138),
    "enemy_hp_raw": lambda r: decode_word_rows(r, 0x121430, 138),
    "enemy_intelligence_raw": lambda r: decode_word_rows(r, 0x1219B0, 138),
    "enemy_attacks": lambda r: decode_word_rows(r, 0x12188C, 138),
    "enemy_defenses": lambda r: decode_word_rows(r, 0x121C60, 138),
    "enemy_speeds": lambda r: decode_word_rows(r, 0x121ABC, 138),
    "enemy_types": lambda r: decode_byte_rows(r, 0x121BD3, 138),
    "enemy_hit_groups": lambda r: decode_byte_rows(r, 0x121D77, 138),
    "enemy_critical_groups": lambda r: decode_byte_rows(r, 0x121E03, 138),
    "enemy_ai_groups": lambda r: decode_byte_rows(r, 0x121E8F, 138),
    "enemy_ai_rows": lambda r: {
        "rows": [
            {
                "index": index,
                "offset": 0x121F1A + index * 20,
                "raw_hex": r[0x121F1A + index * 20:0x121F1A + (index + 1) * 20].hex(),
                "bytes": list(r[0x121F1A + index * 20:0x121F1A + (index + 1) * 20]),
            }
            for index in range(6)
        ]
    },
    "elemental_defense": lambda r: {
        "rows": [
            {
                "index": index,
                "offset": 0x103386 + index * 5,
                "raw_hex": r[0x103386 + index * 5:0x103386 + (index + 1) * 5].hex(),
                "bytes": list(r[0x103386 + index * 5:0x103386 + (index + 1) * 5]),
            }
            for index in range(5)
        ]
    },
    "enemy_reset_level_thresholds": lambda r: decode_byte_rows(r, 0x102490, 10),
    "enemy_reset_rows": lambda r: {
        "rows": [
            {
                "index": index,
                "offset": 0x10249A + index * 10,
                "raw_hex": r[0x10249A + index * 10:0x10249A + (index + 1) * 10].hex(),
                "bytes": list(r[0x10249A + index * 10:0x10249A + (index + 1) * 10]),
            }
            for index in range(10)
        ]
    },
    "recovery_level_thresholds": lambda r: decode_byte_rows(r, 0x100DD0, 10),
    "recovery_divisors": lambda r: decode_byte_rows(r, 0x100DDA, 10),
    "formation_choice_counts": lambda r: decode_byte_rows(r, 0x11F5BA, 76),
    "battle_music": lambda r: decode_byte_rows(r, 0x1007BA, 76),
    "smoke_escape_allowed": lambda r: decode_byte_rows(r, 0x11F76A, 76),
    "accessory_element_resistance": lambda r: decode_byte_rows(r, 0x1656FC, 32),
    "escape_score_rows": lambda r: {
        "rows": [
            {
                "index": index,
                "offset": 0x1686CE + index * 10,
                "raw_hex": r[0x1686CE + index * 10:0x1686CE + (index + 1) * 10].hex(),
                "bytes": list(r[0x1686CE + index * 10:0x1686CE + (index + 1) * 10]),
            }
            for index in range(10)
        ]
    },
    "escape_roll_thresholds": lambda r: decode_byte_rows(r, 0x168732, 20),
    "cure_status_bits": lambda r: decode_byte_rows(r, 0x164FCE, 5),
    "status_initial_frames": lambda r: {
        "rows": [
            {
                "index": index,
                "pointer_offset": 0x101DA6 + index * 4,
                "offset": be32(r, 0x101DA6 + index * 4),
                "value": be16(r, be32(r, 0x101DA6 + index * 4)),
            }
            for index in range(5)
        ]
    },
    "special_progression": lambda r: {
        "rows": [
            {
                "character_id": character,
                "threshold_pointer": be32(r, 0x105A00 + character * 8),
                "move_pointer": be32(r, 0x105A04 + character * 8),
                "thresholds": list(r[be32(r, 0x105A00 + character * 8):be32(r, 0x105A00 + character * 8) + 8]),
                "moves": list(r[be32(r, 0x105A04 + character * 8):be32(r, 0x105A04 + character * 8) + 8]),
            }
            for character in range(1, 8)
        ]
    },
    "battle_item_callbacks": lambda r: {
        "rows": [
            {
                "item_id": item,
                "offset": 0x164720 + item * 4,
                "callback": be32(r, 0x164720 + item * 4),
            }
            for item in range(39)
        ]
    },
    "battle_item_skills": lambda r: {
        "rows": [
            {"item_id": item, "offset": 0x1645EE + item, "skill": r[0x1645EE + item]}
            for item in range(39)
        ]
    },
    "battle_item_target_masks": lambda r: {
        "rows": [
            {
                "item_id": item,
                "enemy_target": bool(r[0x104DAE + (item - 1) // 8] & (1 << ((item - 1) % 8))) if item else None,
                "all_targets": bool(r[0x104DB3 + (item - 1) // 8] & (1 << ((item - 1) % 8))) if item else None,
            }
            for item in range(39)
        ]
    },
    "item_name_streams": lambda r: decode_stream_table(r, 0x7F8D6, 352, 0x7F8D6),
    "item_description_streams": lambda r: decode_stream_table(r, 0x804DC, 352, 0x804DC),
    "tactic_name_streams": lambda r: decode_stream_table(r, 0x80D12, 74, 0x80D12),
    "tactic_description_streams": lambda r: decode_stream_table(r, 0x80FF6, 74, 0x80FF6),
    "key_name_streams": lambda r: decode_stream_table(r, 0x812A6, 9, 0x812A6),
    "interface_skill_name_streams": lambda r: decode_pointer_stream_table(r, 0x6DD4, 20),
    "interface_prompt_streams": lambda r: decode_pointer_stream_table(r, 0xF52A, 5),
    "status_skill_streams": lambda r: decode_pointer_stream_table(r, 0x9B8A, 7),
    "event_dispatch_table": lambda r: {
        "rows": [
            {"opcode": opcode, "offset": 0x4B8E + opcode * 4, "handler": be32(r, 0x4B8E + opcode * 4)}
            for opcode in range(80)
        ]
    },
    "field_sine_quarter": lambda r: decode_word_rows(r, 0x6632, 91),
    "reaction_prefix_templates": lambda r: {
        "rows": [
            {
                "index": index,
                "offset": 0x15950 + index * 10,
                "raw_hex": r[0x15950 + index * 10:0x1595A + index * 10].hex(),
            }
            for index in range(3)
        ]
    },
    "falling_effect_delays": lambda r: decode_byte_rows(r, 0x56F6, 25),
    "formations": lambda r: decode_raw_bank(r, 0x11F7CA, 0x121052 - 0x11F7CA),
    "psg_commands": lambda r: decode_psg_commands(r, 0x1DB1F4, 177),
    "psg_program_pointers": lambda r: decode_absolute_pointer_table(r, 0x1DB4B8, 121),
    "psg_programs": lambda r: decode_psg_programs(r, 0x1DB4B8, 121),
    "pcm_driver_and_descriptors": lambda r: decode_pcm_descriptors(r),
    "font_glyphs": lambda r: {
        "rows": [
            {
                "glyph_id": glyph,
                "offset": 0x814EA + glyph * 32,
                "raw_hex": r[0x814EA + glyph * 32:0x814EA + (glyph + 1) * 32].hex(),
            }
            for glyph in range(1920)
        ]
    },
    "event_message_bank": lambda r: decode_raw_bank(r, 0x8F6AE, 0x98B27 - 0x8F6AE),
    "event_bank": lambda r: decode_raw_bank(r, 0xA79E8, 0xB3386 - 0xA79E8),
    "npc_map_pointer_table": lambda r: decode_absolute_pointer_table(r, 0x9F686, 261),
    "scene_visual_group_pointer_table": lambda r: decode_absolute_pointer_table(r, 0xA1254, 43),
    "scene_visual_group_banks": lambda r: {
        "rows": [
            {
                "visual_group": group,
                "offset": be32(r, 0xA1254 + group * 4),
                "raw_hex": r[be32(r, 0xA1254 + group * 4):be32(r, 0xA1254 + group * 4) + 0x1000].hex(),
            }
            for group in range(43)
        ]
    },
    "treasure_records": lambda r: {
        "rows": [
            {
                "index": index,
                "offset": 0x9EC12 + index * 8,
                "map_id": be16(r, 0x9EC12 + index * 8),
                "cell_index": be16(r, 0x9EC12 + index * 8 + 2),
                "x": be16(r, 0x9EC12 + index * 8 + 4),
                "y": be16(r, 0x9EC12 + index * 8 + 6),
                "raw_hex": r[0x9EC12 + index * 8:0x9EC1A + index * 8].hex(),
            }
            for index in range(232)
        ]
    },
    "npc_conversation_pointer_words": lambda r: decode_word_rows(r, 0xA3BD0, 176),
    "probability_hit_rows": lambda r: {
        "rows": [
            {
                "row": row,
                "offset": 0x122478 + row * 20,
                "values": list(r[0x122478 + row * 20:0x12248C + row * 20]),
                "raw_hex": r[0x122478 + row * 20:0x12248C + row * 20].hex(),
            }
            for row in range(20)
        ]
    },
    "zhang_fei_flare": decode_zhang_fei_flare,
    "critical_attack_notices": lambda r: {
        "rows": [
            {
                "side": side,
                "delay_rom_offset": timer,
                "encoded_delay": r[timer],
                "notice_ticks": r[timer] & 0x7F,
                "font_command_offset": font,
                "font_commands": [[be16(r, at), be16(r, at + 2)] for at in range(font, font + 16, 4)],
                "banner_index": banner,
                "tile_box": list(r[0x101808 + 8 * banner:0x10180C + 8 * banner]),
            }
            for side, timer, font, banner in (("party", 0x102C9D, 0x1063D6, 0), ("enemy", 0x1025BD, 0x1063E8, 1))
        ]
    },
    "probability_critical_rows": lambda r: {
        "rows": [
            {
                "row": row,
                "offset": 0x122608 + row * 20,
                "values": list(r[0x122608 + row * 20:0x12261C + row * 20]),
                "raw_hex": r[0x122608 + row * 20:0x12261C + row * 20].hex(),
            }
            for row in range(20)
        ]
    },
    "probability_party_level_rolls": lambda r: {
        "rows": [
            {
                "row": row,
                "offset": 0x1222E8 + row * 20,
                "values": list(r[0x1222E8 + row * 20:0x1222FC + row * 20]),
                "raw_hex": r[0x1222E8 + row * 20:0x1222FC + row * 20].hex(),
            }
            for row in range(10)
        ]
    },
    "probability_enemy_level_rolls": lambda r: {
        "rows": [
            {
                "row": row,
                "offset": 0x1223B0 + row * 20,
                "values": list(r[0x1223B0 + row * 20:0x1223C4 + row * 20]),
                "raw_hex": r[0x1223B0 + row * 20:0x1223C4 + row * 20].hex(),
            }
            for row in range(10)
        ]
    },
    "atb_speed_thresholds": lambda r: decode_word_rows(r, 0x100A5C, 13),
    "atb_periods": lambda r: decode_byte_rows(r, 0x100A76, 14),
}


TABLE_META = {
    "shop_catalogs": {"offset": 0x11644, "length": 18 * 98, "keys": ["shop_id"], "row_shape": "count + 48 item words"},
    "item_prices": {"offset": 0x11D28, "length": 353 * 2, "keys": ["item_id"]},
    "item_types": {"offset": 0x11FEA, "length": 512, "keys": ["item_id"]},
    "field_equipment_rows": {"offset": 0x121EA, "length": 369 * 12, "keys": ["item_id"]},
    "battle_equipment_rows": {"offset": 0x188F1C, "length": 369 * 12, "keys": ["item_id"]},
    "weapon_attack_rows": {"offset": 0x189168, "length": 369 * 12, "keys": ["item_id"], "indexing": "ROM item selector"},
    "skill_equipment_rows": {"offset": 0x189168, "length": 369 * 12, "keys": ["item_id"], "indexing": "skill selector"},
    "enemy_xp_rewards": {"offset": 0x121774, "length": 138 * 2, "keys": ["enemy_id"]},
    "enemy_gold_rewards": {"offset": 0x12165C, "length": 138 * 2, "keys": ["enemy_id"]},
    "enemy_max_mp": {"offset": 0x121544, "length": 138 * 2, "keys": ["enemy_id"]},
    "enemy_sprite_widths": {"offset": 0x12105B, "length": 138, "keys": ["enemy_id"]},
    "enemy_sprite_heights": {"offset": 0x1210E7, "length": 138, "keys": ["enemy_id"]},
    "enemy_levels": {"offset": 0x12139F, "length": 138, "keys": ["enemy_id"]},
    "enemy_hp_raw": {"offset": 0x121430, "length": 138 * 2, "keys": ["enemy_id"], "note": "raw ROM values; do not normalize to legacy runtime HP"},
    "enemy_intelligence_raw": {"offset": 0x1219B0, "length": 138 * 2, "keys": ["enemy_id"], "note": "raw ROM values"},
    "enemy_attacks": {"offset": 0x12188C, "length": 138 * 2, "keys": ["enemy_id"]},
    "enemy_defenses": {"offset": 0x121C60, "length": 138 * 2, "keys": ["enemy_id"]},
    "enemy_speeds": {"offset": 0x121ABC, "length": 138 * 2, "keys": ["enemy_id"]},
    "enemy_types": {"offset": 0x121BD3, "length": 138, "keys": ["enemy_id"]},
    "enemy_hit_groups": {"offset": 0x121D77, "length": 138, "keys": ["enemy_id"]},
    "enemy_critical_groups": {"offset": 0x121E03, "length": 138, "keys": ["enemy_id"]},
    "enemy_ai_groups": {"offset": 0x121E8F, "length": 138, "keys": ["enemy_id"]},
    "enemy_ai_rows": {"offset": 0x121F1A, "length": 6 * 20, "keys": ["ai_group"]},
    "elemental_defense": {"offset": 0x103386, "length": 5 * 5, "keys": ["row"]},
    "enemy_reset_level_thresholds": {"offset": 0x102490, "length": 10, "keys": ["level_band"]},
    "enemy_reset_rows": {"offset": 0x10249A, "length": 10 * 10, "keys": ["level_band", "roll"]},
    "recovery_level_thresholds": {"offset": 0x100DD0, "length": 10, "keys": ["level_band"]},
    "recovery_divisors": {"offset": 0x100DDA, "length": 10, "keys": ["level_band"]},
    "formation_choice_counts": {"offset": 0x11F5BA, "length": 76, "keys": ["formation_kind"]},
    "battle_music": {"offset": 0x1007BA, "length": 76, "keys": ["formation_kind"]},
    "smoke_escape_allowed": {"offset": 0x11F76A, "length": 76, "keys": ["formation_kind"]},
    "accessory_element_resistance": {"offset": 0x1656FC, "length": 32, "keys": ["entry"]},
    "escape_score_rows": {"offset": 0x1686CE, "length": 10 * 10, "keys": ["row", "column"]},
    "escape_roll_thresholds": {"offset": 0x168732, "length": 20, "keys": ["roll"]},
    "cure_status_bits": {"offset": 0x164FCE, "length": 5, "keys": ["status"]},
    "status_initial_frames": {"offset": 0x101DA6, "length": 5 * 4, "keys": ["status"], "target": "pointer table"},
    "special_progression": {"offset": 0x105A00, "length": 7 * 8, "keys": ["character_id"], "target": "pointer pairs"},
    "battle_item_callbacks": {"offset": 0x164720, "length": 39 * 4, "keys": ["item_id"]},
    "battle_item_skills": {"offset": 0x1645EE, "length": 39, "keys": ["item_id"]},
    "battle_item_target_masks": {"offset": 0x104DAE, "length": 10, "keys": ["item_id"]},
    "item_name_streams": {"offset": 0x7F8D6, "length": 352 * 2, "keys": ["item_id"], "target": "pointer-relative streams"},
    "item_description_streams": {"offset": 0x804DC, "length": 352 * 2, "keys": ["item_id"], "target": "pointer-relative streams"},
    "tactic_name_streams": {"offset": 0x80D12, "length": 74 * 2, "keys": ["tactic_id"], "target": "pointer-relative streams"},
    "tactic_description_streams": {"offset": 0x80FF6, "length": 74 * 2, "keys": ["tactic_id"], "target": "pointer-relative streams"},
    "key_name_streams": {"offset": 0x812A6, "length": 9 * 2, "keys": ["key_id"], "target": "pointer-relative streams"},
    "interface_skill_name_streams": {"offset": 0x6DD4, "length": 20 * 4, "keys": ["skill_id"], "target": "absolute pointer streams"},
    "interface_prompt_streams": {"offset": 0xF52A, "length": 5 * 4, "keys": ["prompt_id"], "target": "absolute pointer streams"},
    "status_skill_streams": {"offset": 0x9B8A, "length": 7 * 4, "keys": ["actor_id"], "target": "absolute pointer streams"},
    "event_dispatch_table": {"offset": 0x4B8E, "length": 80 * 4, "keys": ["opcode"]},
    "field_sine_quarter": {"offset": 0x6632, "length": 91 * 2, "keys": ["quarter_index"]},
    "reaction_prefix_templates": {"offset": 0x15950, "length": 3 * 10, "keys": ["template_id"]},
    "falling_effect_delays": {"offset": 0x56F6, "length": 25, "keys": ["delay_index"]},
    "formations": {"offset": 0x11F7CA, "length": 0x121052 - 0x11F7CA, "keys": ["formation_bank"], "row_shape": "raw byte bank"},
    "psg_commands": {"offset": 0x1DB1F4, "length": 177 * 4, "keys": ["command_id"]},
    "psg_program_pointers": {"offset": 0x1DB4B8, "length": 121 * 4, "keys": ["program_id"], "target": "absolute pointer table"},
    "psg_programs": {"offset": 0x1DB4B8, "length": 121 * 4, "keys": ["program_id"], "target": "terminated streams"},
    "pcm_driver_and_descriptors": {"offset": 0x1E3B00, "length": 2, "keys": ["sample_id"], "target": "driver length word; streams decoded separately"},
    "font_glyphs": {"offset": 0x814EA, "length": 1920 * 32, "keys": ["glyph_id"]},
    "event_message_bank": {"offset": 0x8F6AE, "length": 0x98B27 - 0x8F6AE, "keys": ["bank"], "row_shape": "raw byte bank"},
    "event_bank": {"offset": 0xA79E8, "length": 0xB3386 - 0xA79E8, "keys": ["bank"], "row_shape": "raw word/byte bank"},
    "npc_map_pointer_table": {"offset": 0x9F686, "length": 261 * 4, "keys": ["map_slot"], "target": "absolute pointer table"},
    "scene_visual_group_pointer_table": {"offset": 0xA1254, "length": 43 * 4, "keys": ["visual_group"], "target": "absolute pointer table"},
    "scene_visual_group_banks": {"offset": 0xA1254, "length": 43 * 4, "keys": ["visual_group"], "target": "pointer targets; 0x1000-byte banks"},
    "treasure_records": {"offset": 0x9EC12, "length": 232 * 8, "keys": ["treasure_index"]},
    "npc_conversation_pointer_words": {"offset": 0xA3BD0, "length": 176 * 2, "keys": ["conversation_group"]},
    "probability_hit_rows": {"offset": 0x122478, "length": 20 * 20, "keys": ["attacker_level_band", "defender_level_band"]},
    "zhang_fei_flare": {"offset": 0x10382A, "length": 0x18719E - 0x10382A, "keys": ["battle_actor_id"]},
    "critical_attack_notices": {"offset": 0x101808, "length": 0x1063FA - 0x101808, "keys": ["side"]},
    "probability_critical_rows": {"offset": 0x122608, "length": 20 * 20, "keys": ["attacker_level_band", "defender_level_band"]},
    "probability_party_level_rolls": {"offset": 0x1222E8, "length": 10 * 20, "keys": ["level_band", "roll"]},
    "probability_enemy_level_rolls": {"offset": 0x1223B0, "length": 10 * 20, "keys": ["level_band", "roll"]},
    "atb_speed_thresholds": {"offset": 0x100A5C, "length": 13 * 2, "keys": ["speed_band"]},
    "atb_periods": {"offset": 0x100A76, "length": 14, "keys": ["speed_band"]},
}


UNRESOLVED = {
    "map_encounter_types": "Table base and representation are not yet independently recovered.",
    "formation_semantics": "Raw formation bank is exported; row boundaries and kind/choice indexing still require REA-confirmed decoding.",
    "event_bank_semantics": "Raw event bank is exported; opcode graph/root dispatch semantics still require a dedicated decoder.",
    "event_messages": "Raw message bank is exported; segment/count/stream decoding still requires a dedicated decoder.",
    "npc_map_records": "Map pointer table is exported; variable record layout and sentinel semantics still require confirmation.",
    "npc_conversations": "Group and variant bank contracts are not yet independently recovered.",
    "field_behavior_rules": "ROM source bank for the imported FBR1 intermediate bank is not yet located.",
    "field_object_maps": "ROM source bank for the imported FBO1 intermediate bank is not yet located.",
    "field_art": "ROM source bank for the imported FBA1 intermediate bank is not yet located.",
    "scene_layer_assets": "Visual metadata banks are exported; palette/layout/attribute/block/tile layer pointers still require decoding.",
    "pcm_sample_streams": "Descriptor rows and hashes are exported; sample byte streams are in the complete ROM export but not duplicated per sample.",
}


def export_candidate_index(rea_export: Path) -> dict:
    pattern = re.compile(
        r"0x([0-9a-f]{8})\s+(?:lea|movea)\.l\s+0x([0-9a-f]+)\.l"
    )
    references = defaultdict(list)
    total = 0
    for path in sorted((rea_export / "m68k-linear-disassembly").glob("*.txt")):
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            match = pattern.search(line)
            if not match:
                continue
            source = int(match.group(1), 16)
            target = int(match.group(2), 16)
            if 0 <= target < ROM_SIZE:
                references[target].append(source)
                total += 1
    rows = []
    for target, sources in sorted(references.items()):
        rows.append({
            "target_offset": target,
            "target_hex": f"0x{target:06x}",
            "reference_count": len(sources),
            "source_offsets": sorted(set(sources)),
        })
    return {
        "kind": "rea-m68k-rom-absolute-reference-index",
        "reference_count": total,
        "unique_targets": len(rows),
        "rows": rows,
    }


def export_tables(rom: bytes, rea_export: Path, staging: Path) -> tuple[list[dict], dict]:
    exports = []
    for name, decoder in TABLE_DECODERS.items():
        meta = TABLE_META[name]
        start = meta["offset"]
        length = meta["length"]
        raw = rom[start:start + length]
        if len(raw) != length:
            raise ValueError(f"Truncated table {name}")
        decoded = decoder(rom)
        document = {
            "schema": 1,
            "kind": name,
            "source": {"offset": start, "length": length, "sha256": digest_bytes(raw)},
            "keys": meta.get("keys", []),
            "indexing": meta.get("indexing"),
            "target": meta.get("target"),
            **decoded,
        }
        path = staging / "tables" / f"{name}.json"
        path.parent.mkdir(parents=True, exist_ok=True)
        write_json(path, document)
        exports.append({
            "name": name,
            "file": f"tables/{name}.json",
            "status": "decoded",
            **meta,
            "sha256": digest_bytes(raw),
        })
    candidates = export_candidate_index(rea_export)
    write_json(staging / "rea-candidate-index.json", candidates)
    return exports, candidates


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=ROOT / "吞食天地3.bin")
    parser.add_argument("--rea-export", type=Path, default=ROOT / "build/original-bin-rea-direct-v1")
    parser.add_argument("--output", type=Path, default=ROOT / "build/original-bin-tables-v1")
    args = parser.parse_args()

    source = args.source.resolve()
    rea_export = args.rea_export.resolve()
    output = args.output.resolve()
    rom = source.read_bytes()
    if len(rom) != ROM_SIZE or digest_bytes(rom) != EXPECTED_SHA256:
        raise ValueError("Source is not the confirmed original BIN")
    if not (rea_export / "manifest.json").is_file():
        raise ValueError("REA direct export manifest is missing")
    if output.exists():
        raise ValueError(f"Output already exists: {output}")

    output.parent.mkdir(parents=True, exist_ok=True)
    staging = Path(tempfile.mkdtemp(prefix=output.name + ".staging-", dir=output.parent))
    staging = staging.resolve()
    try:
        exports, candidates = export_tables(rom, rea_export, staging)
        unresolved = [
            {"name": name, "status": "unresolved", "reason": reason}
            for name, reason in UNRESOLVED.items()
        ]
        manifest = {
            "schema": 1,
            "kind": "original-bin-direct-semantic-tables",
            "source": {"name": source.name, "sha256": digest_bytes(rom), "size": len(rom)},
            "rea_export": str(rea_export),
            "decoded_table_count": len(exports),
            "unresolved_table_count": len(unresolved),
            "exports": exports,
            "unresolved": unresolved,
            "candidate_index": {
                "file": "rea-candidate-index.json",
                "reference_count": candidates["reference_count"],
                "unique_targets": candidates["unique_targets"],
            },
            "non_inputs": ["editable_assets", "build resources", "native decoded catalogs"],
        }
        write_json(staging / "manifest.json", manifest)
        staging.rename(output)
    except Exception:
        if staging.exists():
            import shutil
            build_root = (ROOT / "build").resolve()
            if build_root not in staging.parents:
                raise
            shutil.rmtree(staging)
        raise

    print(json.dumps({
        "passed": True,
        "output": str(output),
        "decoded_tables": len(exports),
        "unresolved_tables": len(UNRESOLVED),
        "candidate_references": candidates["reference_count"],
        "candidate_targets": candidates["unique_targets"],
    }))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
