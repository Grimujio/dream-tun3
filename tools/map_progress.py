"""Validate the editable map rules and publish a named progress resource."""
import json
from pathlib import Path
from character_packages import read_source
from editable_assets import WORLD_ATTRIBUTE_CELLS
from map_catalog import load as load_map_catalog
from story_schema import fields, name, number, progress_attribute, progress_trigger


def _load_scene_dimensions(source_root):
    scenes_dir = Path(source_root) / 'scenes'
    if not scenes_dir.is_dir():
        scenes_dir = Path(__file__).resolve().parents[1] / 'editable_assets' / 'scenes'
    if not scenes_dir.is_dir():
        return {}, None, {}
    catalog = load_map_catalog(scenes_dir.parent)
    dims = {}
    overworld_map = None
    overworld_locations = {}
    table_path = scenes_dir / 'overworld_locations.json'
    if table_path.is_file():
        doc = json.loads(table_path.read_text(encoding='utf-8'))
        overworld_map = catalog.map_id(doc['map'])
        base_record = catalog.scene(doc['base_scene'])
        base_name = f'{catalog.map_id(base_record.map_name):04X}_{base_record.visual:04X}'
        base_scene = json.loads((scenes_dir / base_name / 'scene.json').read_text(encoding='utf-8'))
        dims[overworld_map] = (base_scene['width'], base_scene['height'])
        for loc in doc['locations']:
            if 'tile' in loc:
                overworld_locations[loc['name']] = (loc['tile']['x'], loc['tile']['y'])
    for scene in sorted(scenes_dir.iterdir()):
        if not scene.is_dir() or '_' not in scene.name:
            continue
        try:
            map_id = int(scene.name.split('_')[0], 16)
        except ValueError:
            continue
        if map_id in dims:
            continue
        scene_file = scene / 'scene.json'
        if scene_file.is_file():
            sc = json.loads(scene_file.read_text(encoding='utf-8'))
            dims[map_id] = (sc['width'], sc['height'])
    return dims, overworld_map, overworld_locations


def compile_map_progress(source_root, path, npc_scenes):
    source = read_source(source_root, path)
    fields(source, ('schema', 'flags', 'maps'))
    if source['schema'] != 2:
        raise ValueError('Unsupported map progress schema')
    flags = source['flags']
    if not isinstance(flags, list) or not flags or any(not isinstance(flag, str) for flag in flags):
        raise ValueError('Invalid progress flag declarations')
    for flag in flags:
        name(flag)
    if len(set(flags)) != len(flags):
        raise ValueError('Duplicate progress flag declaration')
    catalog = load_map_catalog(source_root)
    npc_map_names = {catalog.map_name(int(key)) for key in npc_scenes['maps']}
    if not isinstance(source['maps'], dict) or set(source['maps']) != npc_map_names:
        raise ValueError('Map progress declarations must cover the scene maps')
    dims, overworld_map, overworld_locations = _load_scene_dimensions(source_root)
    known = set(flags)
    compiled_maps = {}
    for map_key, rules in source['maps'].items():
        map_id = catalog.map_id(map_key)
        if not isinstance(rules, list) or len(rules) > WORLD_ATTRIBUTE_CELLS:
            raise ValueError('Invalid progress map rules: ' + map_key)
        compiled_rules = []
        for rule in rules:
            if 'location' in rule:
                fields(rule, ('when', 'location', 'trigger'), ('passage',))
                if map_id != overworld_map:
                    raise ValueError(f'Map {map_key} cannot reference overworld location')
                loc_name = rule['location']
                if not isinstance(loc_name, str) or loc_name not in overworld_locations:
                    raise ValueError(f'Unknown overworld location in map_progress: {loc_name!r}')
                x, y = overworld_locations[loc_name]
                width, height = dims[map_id]
                if not (0 <= x < width and 0 <= y < height):
                    raise ValueError(f'Location {loc_name!r} outside map {map_key} dimensions')
                cell = y * width + x
            elif 'x' in rule or 'y' in rule:
                fields(rule, ('when', 'x', 'y', 'trigger'), ('passage',))
                if map_id not in dims:
                    raise ValueError(f'Missing scene dimensions for map {map_key}')
                width, height = dims[map_id]
                x = number(rule['x'], width - 1)
                y = number(rule['y'], height - 1)
                cell = y * width + x
            else:
                raise ValueError('Map progress rule needs location or x and y')
            condition = rule['when']
            if type(condition) is not bool:
                fields(condition, ('flag',))
                if name(condition['flag']) not in known:
                    raise ValueError('Unknown map progress flag')
            trigger = progress_trigger(rule['trigger'])
            passage = rule.get('passage')
            if trigger is None:
                if passage not in ('open', 'conditional'):
                    raise ValueError('Map progress rule without trigger needs passage open or conditional')
            elif passage is not None:
                raise ValueError('Map progress rule with trigger cannot declare passage')
            compiled_rules.append({'when': condition, 'cell': cell,
                                   'attribute': progress_attribute(trigger, passage), 'trigger': trigger})
        compiled_maps[str(map_id)] = compiled_rules
    return {'schema': source['schema'], 'flags': flags, 'maps': compiled_maps}
