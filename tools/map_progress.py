"""Validate named map flags and progress rules into one compact resource."""
import json
from pathlib import Path

from character_packages import read_source
from editable_assets import WORLD_PASSAGE_CELLS, validate_scene_extent
from map_catalog import load as load_map_catalog
from story_schema import PASSAGES, fields, name, number, progress_trigger


def _load_scene_dimensions(source_root):
    scenes_dir = Path(source_root) / "scenes"
    if not scenes_dir.is_dir():
        scenes_dir = Path(__file__).resolve().parents[1] / "editable_assets" / "scenes"
    if not scenes_dir.is_dir():
        return {}, None, {}
    catalog = load_map_catalog(scenes_dir.parent)
    dims = {}
    overworld_map = None
    overworld_locations = {}
    table_path = scenes_dir / "overworld_locations.json"
    if table_path.is_file():
        doc = json.loads(table_path.read_text(encoding="utf-8"))
        overworld_map = catalog.map_id(doc["map"])
        base_record = catalog.scene(doc["base_scene"])
        base_name = f'{catalog.map_id(base_record.map_name):04X}_{base_record.visual:04X}'
        base_file = scenes_dir / base_name / "scene.json"
        base_scene = json.loads(base_file.read_text(encoding="utf-8"))
        dims[overworld_map] = validate_scene_extent(base_scene["width"], base_scene["height"], base_file)
        for loc in doc["locations"]:
            if "tile" in loc:
                overworld_locations[loc["name"]] = (loc["tile"]["x"], loc["tile"]["y"])
    for scene in sorted(scenes_dir.iterdir()):
        if not scene.is_dir() or "_" not in scene.name:
            continue
        try:
            map_id = int(scene.name.split("_")[0], 16)
        except ValueError:
            continue
        if map_id in dims:
            continue
        scene_file = scene / "scene.json"
        if scene_file.is_file():
            sc = json.loads(scene_file.read_text(encoding="utf-8"))
            dims[map_id] = validate_scene_extent(sc["width"], sc["height"], scene_file)
    return dims, overworld_map, overworld_locations


def compile_progress_flags(source_root, path):
    source = read_source(source_root, path)
    fields(source, ("schema", "flags"))
    if source["schema"] != 1:
        raise ValueError("Unsupported progress flags schema")
    flags = source["flags"]
    if not isinstance(flags, list) or not flags or any(not isinstance(flag, str) for flag in flags):
        raise ValueError("Invalid progress flag declarations")
    for flag in flags:
        name(flag)
    if len(set(flags)) != len(flags):
        raise ValueError("Duplicate progress flag declaration")
    return {"schema": 1, "flags": flags}


def compile_map_progress(source_root, path, flags_document):
    source = read_source(source_root, path)
    fields(source, ("schema", "maps"))
    if source["schema"] != 3:
        raise ValueError("Unsupported map progress schema")
    flags = flags_document["flags"]
    known = set(flags)
    catalog = load_map_catalog(source_root)
    if not isinstance(source["maps"], dict):
        raise ValueError("Map progress declarations must be an object")
    dims, overworld_map, overworld_locations = _load_scene_dimensions(source_root)
    compiled_maps = {}
    for map_key, rules in source["maps"].items():
        map_id = catalog.map_id(map_key)
        if map_id not in dims:
            raise ValueError(f"Missing scene dimensions for map {map_key}")
        if not isinstance(rules, list):
            raise ValueError("Invalid progress map rules: " + map_key)
        compiled_rules = []
        for index, rule in enumerate(rules):
            location = f"map_progress/maps/{map_key}/{index}"
            fields(rule, ("when", "passage"),
                   ("x", "y", "location", "cells", "rect", "trigger"))
            selectors = [key for key in ("location", "cells", "rect") if key in rule]
            if "x" in rule or "y" in rule:
                if "x" not in rule or "y" not in rule:
                    raise ValueError(f"{location}: x and y must be declared together")
                selectors.append("xy")
            if len(selectors) != 1:
                raise ValueError(f"{location}: declare exactly one of location, x/y, cells or rect")
            width, height = dims[map_id]

            def coordinate(x, y):
                return number(y, height - 1) * width + number(x, width - 1)

            cells = []
            if selectors[0] == "location":
                if map_id != overworld_map:
                    raise ValueError(f"{location}: only the overworld can reference a location")
                loc_name = rule["location"]
                if not isinstance(loc_name, str) or loc_name not in overworld_locations:
                    raise ValueError(f"{location}: unknown overworld location {loc_name!r}")
                cells.append(coordinate(*overworld_locations[loc_name]))
            elif selectors[0] == "xy":
                cells.append(coordinate(rule["x"], rule["y"]))
            elif selectors[0] == "cells":
                if not isinstance(rule["cells"], list) or not rule["cells"]:
                    raise ValueError(f"{location}/cells: expected a non-empty coordinate list")
                for cell_index, cell in enumerate(rule["cells"]):
                    if not isinstance(cell, list) or len(cell) != 2:
                        raise ValueError(f"{location}/cells/{cell_index}: expected [x, y]")
                    cells.append(coordinate(cell[0], cell[1]))
            else:
                rect = rule["rect"]
                if not isinstance(rect, list) or len(rect) != 4:
                    raise ValueError(f"{location}/rect: expected [x, y, width, height]")
                x, y = number(rect[0], width - 1), number(rect[1], height - 1)
                rect_width, rect_height = number(rect[2], width), number(rect[3], height)
                if not rect_width or not rect_height or x + rect_width > width or y + rect_height > height:
                    raise ValueError(f"{location}/rect: region is empty or outside the map")
                for cell_y in range(y, y + rect_height):
                    for cell_x in range(x, x + rect_width):
                        cells.append(cell_y * width + cell_x)
            if len(set(cells)) != len(cells):
                raise ValueError(f"{location}: duplicate cell in one progress rule")
            if len(compiled_rules) + len(cells) > WORLD_PASSAGE_CELLS:
                raise ValueError(f"{location}: map progress exceeds {WORLD_PASSAGE_CELLS} rules")

            condition = rule["when"]
            if type(condition) is not bool:
                fields(condition, ("flag",))
                if name(condition["flag"]) not in known:
                    raise ValueError(f"{location}: unknown map progress flag")
            passage = rule["passage"]
            if passage not in PASSAGES:
                raise ValueError(f"{location}/passage: unknown terrain passage {passage!r}")
            trigger = progress_trigger(rule.get("trigger"))
            for cell in cells:
                compiled = {"when": condition, "cell": cell, "passage": passage}
                if trigger is not None:
                    compiled["trigger"] = trigger
                compiled_rules.append(compiled)
        if compiled_rules:
            compiled_maps[str(map_id)] = compiled_rules
    return {"schema": 3, "maps": compiled_maps}
