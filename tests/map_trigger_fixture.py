"""Author a new map and its three triggers in an isolated source tree."""
import argparse
import json
from pathlib import Path
import shutil
import sys


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
from map_catalog import load
NEW_MAP = 0x7AA0
NEW_SCENE = '7AA0_7AA0'
NEW_MAP_NAME = '夹具/地图'
NEW_SCENE_NAME = '夹具/地图/主场景'
NEW_FLAGS = ('夹具·踩格', '夹具·碰壁', '夹具·确认')


def read(path):
    return json.loads(path.read_bytes())


def write(path, value):
    temporary = path.with_suffix(path.suffix + '.fixture')
    temporary.write_text(json.dumps(value, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    temporary.replace(path)


def prepare(source, route, editable_root=ROOT / 'editable_assets'):
    shutil.copytree(editable_root, source)
    manifest_path = source / 'story/campaign.json'
    manifest = read(manifest_path)
    main_path = source / 'story/chapters/world.json'
    main = read(main_path)
    original_catalog = load(source)
    start_scene = main['start']['map']
    start_map_name = original_catalog.scene(start_scene).map_name
    start_map, start_visual = original_catalog.scene_id(start_scene)

    scene_root = source / 'scenes'
    template = scene_root / '2804_2811'
    destination = scene_root / NEW_SCENE
    shutil.copytree(template, destination)
    scene_path = destination / 'scene.json'
    scene = read(scene_path)
    scene['passage'] = [['open'] * scene['width'] for _ in range(scene['height'])]
    scene['passage'][2][5] = 'conditional'
    scene['passage'][3][4] = 'conditional'
    scene['entry'].update(x=128, y=32, direction='south')
    write(scene_path, scene)

    # A normal interaction on the existing starting map enters the new scene.
    entrance_scene = scene_root / f'{start_map:04X}_{start_visual:04X}' / 'scene.json'
    entrance = read(entrance_scene)
    start_tile = [7, 5]
    entrance['passage'][start_tile[1]][start_tile[0]] = 'conditional'
    write(entrance_scene, entrance)
    documents = {}
    for chapter in manifest['chapters']:
        path = source / chapter
        header = main if path == main_path else read(path)
        documents[path] = header
        for script in header.get('scripts', []):
            script_path = path.with_suffix('') / script
            documents[script_path] = read(script_path)
    for path, document in documents.items():
        changed = False
        for event in document.get('events', {}).values():
            tiles = event.get('tiles', [])
            kept = [tile for tile in tiles if tile['at'] != start_tile or
                    (tile.get('map') != start_map_name and
                     ('scene' not in tile or original_catalog.scene_id(tile['scene']) != (start_map, start_visual)))]
            if len(kept) < len(tiles):
                changed = True
                if kept:
                    event['tiles'] = kept
                else:
                    del event['tiles']
        if changed and path != main_path:
            write(path, document)

    main['world']['map_music'][NEW_MAP_NAME] = 7
    start_region = original_catalog.map(start_map_name).region
    region_name = next(name for name, identity in main['regions'].items() if identity == start_region)
    trigger = main['start']['trigger']
    entrances = main['entries'][region_name]
    for event, triggers in list(entrances.items()):
        if trigger in triggers:
            triggers.remove(trigger)
            if not triggers:
                del entrances[event]
            break
    entrances.setdefault('夹具开场', []).append(trigger)
    main['events']['夹具开场'] = {'steps': [{'op': 'fade_in'}, {'op': 'end'}]}
    main['events']['夹具入口'] = {
        'tiles': [{'scene': start_scene, 'on': 'interact', 'at': start_tile}],
        'steps': [{'op': 'fade_out'}, {'op': 'prepare_scene', 'map': NEW_SCENE_NAME},
                  {'op': 'commit_scene'}, {'op': 'request_map_music'}, {'op': 'fade_in'}, {'op': 'end'}],
    }
    for kind, position, flag in zip(('step', 'bump', 'interact'), ([4, 2], [5, 2], [4, 3]), NEW_FLAGS):
        main['events'][flag] = {
            'tiles': [{'scene': NEW_SCENE_NAME, 'on': kind, 'at': position}],
            'steps': [{'op': 'set_progress', 'flag': flag}, {'op': 'end'}],
        }
    write(main_path, main)

    path = source / manifest['npc_scenes']
    data = read(path)
    data['maps'][NEW_MAP_NAME] = {'actors': []}
    write(path, data)
    flags_path = source / manifest['bindings']
    flags = read(flags_path)
    flags['flags'].update({flag: flag for flag in NEW_FLAGS})
    write(flags_path, flags)
    path = source / 'documents/json/field.json'
    data = read(path)
    data['maps'][NEW_MAP_NAME] = {'objects': [], 'graphics': []}
    write(path, data)

    catalog_path = source / 'scenes/maps.json'
    catalog = read(catalog_path)
    catalog['maps'][NEW_MAP_NAME] = {'id': NEW_MAP, 'region': 0x7A}
    catalog['scenes'][NEW_SCENE_NAME] = {'map': NEW_MAP_NAME, 'visual': NEW_MAP}
    write(catalog_path, catalog)

    write(route, {'max_frames': 5000, 'steps': [
        {'op': 'settle'},
        {'op': 'expect_map', 'map': start_map},
        {'op': 'interact', 'x': start_tile[0], 'y': start_tile[1]},
        {'op': 'expect_map', 'map': NEW_MAP},
        {'op': 'walk', 'x': 4, 'y': 2},
        {'op': 'expect_progress', 'flag': NEW_FLAGS[0]},
        {'op': 'press', 'actions': ['east'], 'frames': 1},
        {'op': 'settle'},
        {'op': 'expect_position', 'x': 4, 'y': 2},
        {'op': 'expect_progress', 'flag': NEW_FLAGS[1]},
        {'op': 'press', 'actions': ['south'], 'frames': 1},
        {'op': 'press', 'actions': ['confirm'], 'frames': 1},
        {'op': 'settle'},
        {'op': 'expect_position', 'x': 4, 'y': 2},
        {'op': 'expect_progress', 'flag': NEW_FLAGS[2]},
    ]})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('route', type=Path)
    args = parser.parse_args()
    for path in (args.source, args.route):
        resolved = path.resolve()
        if not resolved.is_relative_to(ROOT / 'build'):
            parser.error('Fixture paths must be under the project build directory')
    prepare(args.source, args.route)
