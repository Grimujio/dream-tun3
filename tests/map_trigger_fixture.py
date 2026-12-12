"""Author a new map and its three triggers in an isolated source tree."""
import argparse
import json
import os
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
    # Clone input files by hardlink, then replace a changed file without writing its original inode.
    temporary = path.with_suffix(path.suffix + '.fixture')
    temporary.write_text(json.dumps(value, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    temporary.replace(path)


def prepare(source, route):
    shutil.copytree(ROOT / 'editable_assets', source, copy_function=os.link)
    manifest_path = source / 'story/campaign.json'
    manifest = read(manifest_path)
    main_path = source / 'story/chapters/world.json'
    main = read(main_path)
    map_key = str(NEW_MAP)

    scene_root = source / 'scenes'
    template = scene_root / '2804_2811'
    destination = scene_root / NEW_SCENE
    shutil.copytree(template, destination, copy_function=os.link)
    scene_path = destination / 'scene.json'
    scene = read(scene_path)
    scene['passage'] = [['open'] * scene['width'] for _ in range(scene['height'])]
    scene['passage'][2][5] = 'conditional'
    scene['passage'][3][4] = 'conditional'
    scene['entry'].update(x=128, y=32, direction='south')
    write(scene_path, scene)

    # A normal interaction on the existing starting map enters the new scene.
    entrance_scene = scene_root / '0106_010D' / 'scene.json'
    entrance = read(entrance_scene)
    entrance['passage'][5][7] = 'conditional'
    write(entrance_scene, entrance)
    main['world']['map_music'][NEW_MAP_NAME] = 7
    original_catalog = load(source)
    start_region = original_catalog.map(original_catalog.scene(main['start']['map']).map_name).region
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
    main['events']['夹具开场'] = {'steps': [{'name': '亮屏', 'op': 'fade_in'}, {'name': '结束', 'op': 'end'}]}
    main['events']['夹具入口'] = {'steps': [
        {'name': '淡出', 'op': 'fade_out'},
        {'name': '准备', 'op': 'prepare_scene', 'map': NEW_SCENE_NAME},
        {'name': '切换', 'op': 'commit_scene'},
        {'name': '音乐', 'op': 'request_map_music'},
        {'name': '亮屏', 'op': 'fade_in'},
        {'name': '结束', 'op': 'end'},
    ]}
    for flag in NEW_FLAGS:
        main['events'][flag] = {'steps': [{'name': '登记', 'op': 'set_progress', 'flag': flag},
                                           {'name': '结束', 'op': 'end'}]}
    write(main_path, main)

    path = source / manifest['npc_scenes']
    data = read(path)
    data['maps'][NEW_MAP_NAME] = {'actors': []}
    write(path, data)
    path = source / manifest['map_progress']
    data = read(path)
    write(path, data)
    flags_path = source / 'story/flags.json'
    flags = read(flags_path)
    flags['flags'].extend(NEW_FLAGS)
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

    manifest['map_triggers'] = 'story/map_triggers.json'
    write(manifest_path, manifest)
    write(source / manifest['map_triggers'], {'schema': 2, 'scenes': {
        '楼桑村/刘备宅/场景二': [{'on': 'interact', 'at': [7, 5], 'target': '主线/夹具入口/淡出'}],
        NEW_SCENE_NAME: [{'on': kind, 'at': position, 'target': f'主线/{flag}/登记'}
                    for kind, position, flag in zip(('step', 'bump', 'interact'),
                                                    ([4, 2], [5, 2], [4, 3]), NEW_FLAGS)]
    }})
    write(route, {'max_frames': 5000, 'steps': [
        {'op': 'settle'},
        {'op': 'expect_map', 'map': 262},
        {'op': 'interact', 'x': 7, 'y': 5},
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
