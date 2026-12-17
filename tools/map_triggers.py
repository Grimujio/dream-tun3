"""Link explicit map trigger declarations to named runtime event nodes and guard positioned chests."""

from editable_assets import validate_scene_extent
from story_schema import PASSAGE_VALUES, fields, number


def event_tiles(project, linker):
    """Group event-owned tile declarations for the existing map collision checks."""
    result = {'schema': 2, 'maps': {}, 'scenes': {}}
    for namespace in project.namespaces.values():
        package = namespace['package']
        for event, definition in namespace['events'].items():
            if 'tiles' not in definition:
                continue
            path = project.location(package, 'events', event)
            try:
                rows = definition['tiles']
                if not isinstance(rows, list) or not rows:
                    raise ValueError('expected non-empty tile list')
                entry = linker.target(package, '', {'event': event})
                for row in rows:
                    kind = 'map' if 'map' in row else 'scene'
                    fields(row, (kind, 'on', 'at'))
                    target = result[kind + 's'].setdefault(row[kind], [])
                    target.append({'on': row['on'], 'at': row['at'], 'target': entry})
            except (KeyError, ValueError, TypeError) as error:
                raise ValueError(f'{path}/{event}/tiles: {error}') from error
    return result


def place_tiles(files, declarations, catalog, declaration_path="event tiles"):
    """Check geometry and collisions across every chapter, even in a single-chapter build."""
    dimensions = {}
    for name in files:
        prefix = "assets/scenes/"
        suffix = "/scene"
        if not name.startswith(prefix) or not name.endswith(suffix):
            continue
        key = name[len(prefix):-len(suffix)]
        scene = files[name]
        dimensions[key] = validate_scene_extent(scene.width, scene.height, name)

    if declarations is None:
        raise ValueError(f"{declaration_path}: map trigger declarations are required")
    fields(declarations, ("schema", "scenes"), ("maps",))
    if declarations["schema"] != 2 or not isinstance(declarations["scenes"], dict):
        raise ValueError(f"{declaration_path}: invalid map trigger declarations")
    if catalog is None:
        raise ValueError(f"{declaration_path}: a map catalog is required")

    scenes = {key: {} for key in sorted(dimensions)}

    def apply(key, rows, location):
        if key not in dimensions or not isinstance(rows, list):
            raise ValueError(f"{location}: unknown scene or invalid trigger list")
        width, height = dimensions[key]
        cells = scenes[key]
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
                if str(cell) in cells:
                    previous = cells[str(cell)]['target']
                    raise ValueError(f"duplicate trigger at {x},{y}: {previous} and {row['target']}")
            except ValueError as error:
                raise ValueError(f"{item}: {error}") from error
            scenes[key][str(cell)] = {"on": row["on"], "target": row["target"]}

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

    return scenes


def compile_map_triggers(files, events, progress, declarations, catalog):
    nodes = events['nodes']
    scenes = place_tiles(files, declarations, catalog)

    def check(target, location):
        if not isinstance(target, str) or target not in nodes or nodes[target]["op"] in ("invalid", "unsupported"):
            raise ValueError(f"{location}: unknown or unavailable event target {target!r}")

    for scene, cells in scenes.items():
        for cell, tile in cells.items():
            check(tile['target'], f'event tiles/{scene}/{cell}')
    for map_key, rules in progress["maps"].items():
        for index, row in enumerate(rules):
            trigger = row.get("trigger")
            if trigger is not None:
                check(
                    trigger["target"],
                    f"map_progress.json/maps/{map_key}/{index}",
                )
    return {"schema": 2, "scenes": scenes}


def check_treasures(scenes, files, inventory, nodes, declaration_path="inventory.json/treasures/objects"):
    """A positioned chest blocks its cell in every visual and an interact trigger opens it with its reward."""
    treasures = {}
    for index, treasure in enumerate(inventory['treasures']['objects']):
        if 'x' in treasure:
            treasures.setdefault(treasure['map'], []).append((index, treasure))
    checked = set()
    for key, cells in scenes.items():
        map_id = int(key[:4], 16)
        for index, treasure in treasures.get(map_id, []):
            checked.add(map_id)
            cell, reward = treasure['cell'], treasure['reward']
            if files[f'assets/scenes/{key}/scene'].passage[cell] != PASSAGE_VALUES['blocked']:
                raise ValueError(f"{declaration_path}/{index}: chest cell {cell} must stay blocked in {key}")
            tile = cells.get(str(cell), {})
            target = nodes.get(tile.get('target'), {})
            if tile.get('on') != 'interact' or target.get('op') != 'treasure' or target.get('reward') != reward:
                raise ValueError(f"{declaration_path}/{index}: chest cell {cell} needs an interact trigger to a "
                                 f"treasure node granting {reward} in {key}")
    for map_id in sorted(set(treasures) - checked):
        raise ValueError(f'{declaration_path}: map {map_id} has no compiled visual scenes')
