"""Link explicit map trigger declarations to named runtime event nodes."""

from editable_assets import validate_scene_extent
from story_schema import fields, number


def compile_map_triggers(files, events, progress, declarations,
                         declaration_path="story/map_triggers.json", catalog=None):
    nodes = events["nodes"]
    dimensions = {}
    for name in files:
        prefix = "assets/scenes/"
        suffix = "/scene"
        if not name.startswith(prefix) or not name.endswith(suffix):
            continue
        key = name[len(prefix):-len(suffix)]
        scene = files[name]
        dimensions[key] = validate_scene_extent(scene.width, scene.height, name)

    def linked(target, location):
        if not isinstance(target, str) or target not in nodes or nodes[target]["op"] in ("invalid", "unsupported"):
            raise ValueError(f"{location}: unknown or unavailable event target {target!r}")
        return target

    if declarations is None:
        raise ValueError(f"{declaration_path}: map trigger declarations are required")
    fields(declarations, ("schema", "scenes"), ("maps",))
    if declarations["schema"] != 2 or not isinstance(declarations["scenes"], dict):
        raise ValueError(f"{declaration_path}: invalid map trigger declarations")
    if catalog is None:
        raise ValueError(f"{declaration_path}: a map catalog is required")

    scenes = {key: {} for key in sorted(dimensions)}
    authored = {key: set() for key in dimensions}

    def apply(key, rows, location):
        if key not in dimensions or not isinstance(rows, list):
            raise ValueError(f"{location}: unknown scene or invalid trigger list")
        width, height = dimensions[key]
        cells = authored[key]
        for index, row in enumerate(rows):
            item = f"{location}/{index}"
            try:
                fields(row, ("on", "at", "target"))
                if not isinstance(row["at"], list) or len(row["at"]) != 2:
                    raise ValueError("expected [x,y] coordinates")
                x = number(row["at"][0], width - 1)
                y = number(row["at"][1], height - 1)
                if row["on"] not in ("step", "bump", "interact"):
                    raise ValueError("unknown trigger operation")
                cell = y * width + x
                if cell in cells:
                    raise ValueError(f"duplicate trigger at {x},{y}")
                cells.add(cell)
            except ValueError as error:
                raise ValueError(f"{item}: {error}") from error
            scenes[key][str(cell)] = {"on": row["on"], "target": linked(row["target"], item)}

    for key, rows in declarations["scenes"].items():
        location = f"{declaration_path}/scenes/{key}"
        try:
            scene = catalog.playable_scene(key)
        except ValueError as error:
            raise ValueError(f"{location}: {error}") from error
        scene_key = f"{catalog.map_id(scene.map_name):04X}_{scene.visual:04X}"
        apply(scene_key, rows, location)
    broadcasts = declarations.get("maps", {})
    if not isinstance(broadcasts, dict):
        raise ValueError(f"{declaration_path}/maps: invalid map trigger broadcast table")
    for map_key, rows in broadcasts.items():
        location = f"{declaration_path}/maps/{map_key}"
        map_id = catalog.map_id(map_key)
        keys = sorted(key for key in dimensions if int(key.split("_")[0], 16) == map_id)
        if not keys:
            raise ValueError(f"{location}: map has no compiled visual scenes")
        for key in keys:
            apply(key, rows, f"{location}/{key}")

    for map_key, rules in progress["maps"].items():
        for index, row in enumerate(rules):
            trigger = row.get("trigger")
            if trigger is not None:
                trigger["target"] = linked(
                    trigger["target"],
                    f"map_progress.json/maps/{map_key}/{index}",
                )
    return {"schema": 2, "scenes": scenes}
