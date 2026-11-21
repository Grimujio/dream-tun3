"""Compare bounded gameplay/audio data projections across the architecture migration.

This is not an L0-wide waiver. Text, art, events and runtime algorithms
remain outside this check. Every omitted field is named by its structural path.
"""
import argparse
import copy
import datetime
import json
from pathlib import Path

from audit_data_equivalence import describe, differences, digest, source_fingerprint

CONTRACTS = {
    "original_field.json": {
        "scope": "Field definitions, movement cycles, palette, sine table, map object identity/geometry/behavior/facing/walking and graphics placements",
        "omit": {
            "/schema": "Resource schema version",
            "/source_rom_sha256": "ROM provenance",
            "/sources": "ROM table provenance",
            "/definitions/*/source_animation": "Legacy animation-table address; cycles remain compared",
        },
    },
    "original_combat.json": {
        "scope": "Equipment, enemies, probability tables, formations, skill operations/costs, character initial/growth data",
        "omit": {
            "/schema": "Resource schema version, checked by current loaders",
            "/source_rom_sha256": "ROM provenance is removed from the independent resource",
            "/probabilities/source_rom_sha256": "ROM provenance",
            "/formations/source_rom_sha256": "ROM provenance",
            "/characters/*/growth_source": "ROM growth-table address; growth_by_level remains compared",
            "/characters/*/name": "Text is outside the gameplay-data projection",
            "/skills/*/effect_callback": "Removed legacy code address; operation remains compared",
            "/skills/*/semantic_callback": "Removed legacy code address; operation remains compared",
            "/skills/*/palette_source": "Legacy art binding; not a rule value",
            "/skills/*/tile_stream_source": "Legacy art binding; not a rule value",
            "/skills/*/coverage": "Legacy import-analysis annotation",
        },
    },
    "original_inventory.json": {
        "scope": "Prices, categories, equipment, treasures, rewards, compatibility, field costs and battle-item semantics",
        "omit": {
            "/schema": "Resource schema version",
            "/source_rom_sha256": "ROM provenance",
            "/source_hashes": "Import dependency hashes",
            "/treasures/source_rom_sha256": "ROM provenance",
            "/tactic_names": "Text is outside the gameplay-data projection",
            "/battle_items/*/semantic_source": "Removed legacy code address; item semantics remain compared",
        },
    },
    "original_psg.json": {
        "scope": "All PSG commands and program instructions, including operands and timing; not rendered audio",
        "omit": {
            "/schema": "Resource schema version",
            "/source_rom_sha256": "ROM provenance",
            "/commands_source": "ROM command-table provenance",
            "/programs_source": "ROM program-table provenance",
            "/programs/*/source_bytes": "Legacy input extent; instruction arrays remain compared",
        },
    },
    "original_pcm.json": {
        "scope": "PCM sample definitions, driver identity and clock; not decoded asset bytes or rendered audio",
        "omit": {
            "/schema": "Resource schema version",
            "/source_rom_sha256": "ROM provenance",
        },
    },
}


def migrate_field_reference(document):
    """An audit-only, explicit structural mapping, never a runtime reader."""
    result = copy.deepcopy(document)
    for map_id, scene in result["maps"].items():
        for actor in scene["objects"]:
            mode, direction = actor.pop("mode"), actor.pop("direction")
            if type(mode) is not int or mode not in (0, 255):
                raise ValueError("Unreviewed reference field behavior")
            if type(direction) is not int or not 0 <= direction <= 255:
                raise ValueError("Invalid reference field direction")
            if any(key in actor for key in ("name", "behavior", "facing", "walking")):
                raise ValueError("Reference field object already uses the current contract")
            walking = direction < 4
            if mode == 255 and walking:
                raise ValueError("Stationary reference object cannot begin walking")
            actor.update(name=f"field-{map_id}-{actor['x']}-{actor['y']}-kind-{actor['id']}",
                         behavior={0: "wander", 255: "stationary"}[mode],
                         facing=("north", "south", "west", "east")[direction & 3], walking=walking)
    return result


def project(value, omissions, path=(), removed=None):
    if removed is None:
        removed = []
    patterns = {tuple(p.split("/")[1:]): reason for p, reason in omissions.items()}

    def walk(node, tokens, pointer):
        for pattern, reason in patterns.items():
            if len(pattern) == len(tokens) and all(a == b or a == "*" for a, b in zip(pattern, tokens)):
                removed.append({"path": pointer, "reason": reason, "value": describe(node)})
                return None, True
        if isinstance(node, dict):
            result = {}
            for key, child in node.items():
                projected, excluded = walk(child, tokens + (key,), pointer + "/" + key.replace("~", "~0").replace("/", "~1"))
                if not excluded:
                    result[key] = projected
            return result, False
        if isinstance(node, list):
            # Arrays retain their cardinality, ordering and null entries.
            result = []
            for i, child in enumerate(node):
                projected, excluded = walk(child, tokens + (str(i),), pointer + "/" + str(i))
                if excluded:
                    raise ValueError("Projection may omit object fields, not array elements")
                result.append(projected)
            return result, False
        return node, False

    return walk(value, path, "")[0]


def audit(reference, current):
    results = []
    for name, contract in CONTRACTS.items():
        left, right = reference / name, current / name
        entry = {"file": name, "scope": contract["scope"], "omission_contract": contract["omit"]}
        if not left.is_file() or not right.is_file():
            results.append({**entry, "passed": False, "error": "Required file missing"})
            continue
        a_bytes, b_bytes = left.read_bytes(), right.read_bytes()
        a_removed, b_removed = [], []
        original = json.loads(a_bytes)
        if name == "original_field.json":
            original = migrate_field_reference(original)
            entry["reference_mapping"] = "mode 0/255 -> wander/stationary; direction low two bits -> facing; cardinal 0..3 -> walking; identity derived from map/x/y/kind"
            entry["objects"] = sum(len(scene["objects"]) for scene in original["maps"].values())
        current_document = json.loads(b_bytes)
        if name == "original_combat.json":
            from resource_codecs import decode_combat_equipment
            for document in (original, current_document):
                if document.get("schema") == 1:
                    decode_combat_equipment(document)
        a = project(original, contract["omit"], removed=a_removed)
        b = project(current_document, contract["omit"], removed=b_removed)
        changes = list(differences(a, b))
        results.append({**entry, "reference_sha256": digest(a_bytes), "current_sha256": digest(b_bytes),
                        "reference_projection": describe(a), "current_projection": describe(b),
                        "reference_omitted_fields": a_removed, "current_omitted_fields": b_removed,
                        "differences": changes, "passed": not changes})
    return {"kind": "bounded-rule-data-comparison", "reference_role": "auxiliary native data; not BIN equivalence",
            "files": results, "passed": all(r["passed"] for r in results), "whole_l0_complete": False,
            "outside_scope": ["Text and artwork", "Event graph, scene assets and map progress", "Runtime algorithms and random sampling",
                              "Asset decoding and audio synthesis", "Whole-game correctness"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", type=Path, required=True)
    parser.add_argument("--current", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists():
        parser.error("Output already exists; preserve previous evidence")
    root = Path(__file__).resolve().parent.parent
    before = source_fingerprint(root)
    report = audit(args.reference.resolve(), args.current.resolve())
    report.update({"source_fingerprint_files": before[0], "source_fingerprint": before[1],
                   "generated_at": datetime.datetime.now().astimezone().isoformat(),
                   "reference_dir": str(args.reference.resolve()), "current_dir": str(args.current.resolve()),
                   "source_unchanged": before == source_fingerprint(root)})
    report["passed"] = report["passed"] and report["source_unchanged"]
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("x", encoding="utf-8") as stream:
        stream.write(json.dumps(report, ensure_ascii=False, indent=2) + "\n")
    print(json.dumps({"passed": report["passed"], "files": [{"file": r["file"], "passed": r["passed"],
                     "differences": len(r.get("differences", []))} for r in report["files"]]}))
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
