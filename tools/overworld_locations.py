"""Manage editable_assets/scenes/overworld_locations.json."""
import argparse
import json
from pathlib import Path
import re

from map_catalog import load as load_map_catalog
from story_chapters import load_chapters
from story_schema import PASSAGES

ROOT = Path(__file__).resolve().parents[1]
SCENES_DIR = ROOT / 'editable_assets' / 'scenes'
TABLE_PATH = SCENES_DIR / 'overworld_locations.json'
DIRECTIONS = ('north', 'south', 'west', 'east')


def load_table(path=TABLE_PATH):
    doc = json.loads(path.read_text(encoding='utf-8'))
    if doc.get('schema') != 2:
        raise SystemExit(f'{path}: unsupported overworld_locations schema {doc.get("schema")}')
    return doc


def save_table(doc, path=TABLE_PATH):
    path.write_bytes((json.dumps(doc, ensure_ascii=False, indent=2) + '\n').encode('utf-8'))


def load_json(path):
    return json.loads(path.read_text(encoding='utf-8'))


def base_dimensions(doc, scenes_dir=SCENES_DIR):
    catalog = load_map_catalog(scenes_dir.parent)
    record = catalog.scene(doc['base_scene'])
    base_name = f'{catalog.map_id(record.map_name):04X}_{record.visual:04X}'
    base = json.loads((scenes_dir / base_name / 'scene.json').read_text(encoding='utf-8'))
    return base['width'], base['height']


def clamp_camera(gx, gy, width, height):
    return {
        'x': max(0, min(width - 10, gx - 5)),
        'y': max(0, min(height - 7, gy - 3)),
    }


def cmd_list(args):
    doc = load_table(args.table)
    catalog = load_map_catalog(args.table.parent.parent)
    for loc in doc['locations']:
        e = loc['entry']
        tile = loc.get('tile')
        extra = f" tile=({tile['x']},{tile['y']}) block={tile.get('block')} passage={tile.get('passage')}" if tile else ''
        visual = catalog.scene(loc['name']).visual
        print(f"visual={visual:3d} (0x{visual:04X})  name={loc['name']:16s}  grid=({e['x']//32:2d},{e['y']//32:2d})  entry=({e['x']},{e['y']}){extra}")


def cmd_add(args):
    doc = load_table(args.table)
    catalog = load_map_catalog(args.table.parent.parent)
    catalog.map(doc['map'])
    width, height = base_dimensions(doc, args.table.parent)
    if not (0 <= args.gx < width and 0 <= args.gy < height):
        raise SystemExit(f'Coordinates ({args.gx},{args.gy}) outside {width}x{height}')
    used_visuals = {catalog.scene(loc['name']).visual for loc in doc['locations']}
    visual = args.visual if args.visual is not None else (max(used_visuals) + 1 if used_visuals else 0)
    if not 0 <= visual <= 65535:
        raise SystemExit(f'Visual {visual} outside 0..65535')
    if visual in used_visuals:
        raise SystemExit(f'Visual {visual} already exists')
    if any(loc['name'] == args.name for loc in doc['locations']):
        raise SystemExit(f'Location name {args.name!r} already exists')
    if args.name in catalog.scenes:
        raise SystemExit(f"Scene name {args.name!r} already exists")
    if args.direction not in range(len(DIRECTIONS)):
        raise SystemExit('Direction must be 0 north, 1 south, 2 west or 3 east')
    loc = {
        'name': args.name,
        'entry': {'x': args.gx * 32, 'y': args.gy * 32, 'direction': DIRECTIONS[args.direction]},
        'camera_cells': clamp_camera(args.gx, args.gy, width, height),
    }
    if args.block is not None or args.passage is not None:
        tx = args.tile_x if args.tile_x is not None else args.gx
        ty = args.tile_y if args.tile_y is not None else args.gy
        if not (0 <= tx < width and 0 <= ty < height):
            raise SystemExit(f'Tile ({tx},{ty}) outside {width}x{height}')
        tile = {'x': tx, 'y': ty}
        if args.block is not None:
            tile['block'] = args.block
        if args.passage is not None:
            if args.passage not in PASSAGES:
                raise SystemExit(f'Unknown passage {args.passage!r}')
            tile['passage'] = args.passage
        loc['tile'] = tile
    doc['locations'].append(loc)
    order = {item['name']: catalog.scene(item['name']).visual for item in doc['locations']
             if item is not loc}
    order[args.name] = visual
    doc['locations'].sort(key=lambda item: order[item['name']])
    catalog_path = args.table.parent.parent / 'scenes/maps.json'
    catalog_doc = json.loads(catalog_path.read_text(encoding='utf-8'))
    catalog_doc['scenes'][args.name] = {'map': doc['map'], 'visual': visual}
    catalog_path.write_text(json.dumps(catalog_doc, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    save_table(doc, args.table)
    print(f"Added visual={visual} (0x{visual:04X}) {args.name} at grid=({args.gx},{args.gy})")


def cmd_move(args):
    doc = load_table(args.table)
    catalog = load_map_catalog(args.table.parent.parent)
    width, height = base_dimensions(doc, args.table.parent)
    if not (0 <= args.gx < width and 0 <= args.gy < height):
        raise SystemExit(f'Coordinates ({args.gx},{args.gy}) outside {width}x{height}')
    matches = [loc for loc in doc['locations']
               if (args.visual is not None and catalog.scene(loc['name']).visual == args.visual)
               or (args.name is not None and loc['name'] == args.name)]
    if len(matches) != 1:
        raise SystemExit('Specify an existing location by --visual or --name')
    loc = matches[0]
    loc['entry']['x'] = args.gx * 32
    loc['entry']['y'] = args.gy * 32
    loc['camera_cells'] = clamp_camera(args.gx, args.gy, width, height)
    if 'tile' in loc:
        loc['tile']['x'] = args.gx
        loc['tile']['y'] = args.gy
    save_table(doc, args.table)
    print(f"Moved visual={catalog.scene(loc['name']).visual} {loc['name']} to grid=({args.gx},{args.gy})")


def json_members(text, start, opening):
    """Find JSON member spans without reformatting the surrounding script."""
    decoder = json.JSONDecoder()
    whitespace = re.compile(r'\s*')

    def skip(at):
        return whitespace.match(text, at).end()

    start = skip(start)
    if text[start] != opening:
        raise ValueError('Expected a JSON object or list at the tile declaration')
    closing = '}' if opening == '{' else ']'
    cursor, index = skip(start + 1), 0
    while text[cursor] != closing:
        if opening == '{':
            key, end = decoder.raw_decode(text, cursor)
            cursor = skip(skip(end) + 1)
        else:
            key = index
        _, end = decoder.raw_decode(text, cursor)
        yield key, (cursor, end)
        cursor = skip(end)
        if text[cursor] == ',':
            cursor = skip(cursor + 1)
        index += 1


def shifted_event_files(source, project, map_name, dx, dy):
    """Plan edits only for loaded events that own a tile on the shifted map."""
    catalog = load_map_catalog(source)
    edits = {}
    for package, namespace in project.namespaces.items():
        for event, definition in namespace['events'].items():
            for index, tile in enumerate(definition.get('tiles', [])):
                origin = catalog.playable_scene(tile['scene']).map_name if 'scene' in tile else tile['map']
                if origin != map_name:
                    continue
                filename = project.location(package, 'events', event)
                coordinates = tile['at']
                if (not isinstance(coordinates, list) or len(coordinates) != 2 or
                        any(type(point) is not int for point in coordinates)):
                    raise ValueError(f'{filename}/{event}/tiles/{index}: expected two integer coordinates')
                edits.setdefault(source / filename, {}).setdefault(event, {})[index] = coordinates

    files = {}
    count = 0
    for path, events in edits.items():
        text = path.read_bytes().decode('utf-8')
        event_start, _ = dict(json_members(text, 0, '{'))['events']
        event_spans = dict(json_members(text, event_start, '{'))
        replacements = []
        for event, changed_tiles in events.items():
            tiles_start, _ = dict(json_members(text, event_spans[event][0], '{'))['tiles']
            for index, (tile_start, _) in json_members(text, tiles_start, '['):
                if index not in changed_tiles:
                    continue
                start, end = dict(json_members(text, tile_start, '{'))['at']
                numbers = list(re.finditer(r'-?[0-9]+', text[start:end]))
                if [int(number[0]) for number in numbers] != changed_tiles[index]:
                    raise ValueError(f'{path}/{event}/tiles/{index}: tile coordinates changed during edit')
                for number, offset in zip(numbers, (dx, dy)):
                    replacements.append((start + number.start(), start + number.end(), str(int(number[0]) + offset)))
                count += 1
        for start, end, number in sorted(replacements, reverse=True):
            text = text[:start] + number + text[end:]
        files[path] = text.encode('utf-8')
    return files, count


def cmd_shift(args):
    doc = load_table(args.table)
    map_name = doc['map']
    source = args.table.parent.parent
    project = None if args.table_only else load_chapters(source)
    event_files, trigger_shifted = ({}, 0) if project is None else shifted_event_files(
        source, project, map_name, args.dx, args.dy)
    for loc in doc['locations']:
        loc['entry']['x'] += args.dx * 32
        loc['entry']['y'] += args.dy * 32
        loc['camera_cells']['x'] = max(0, loc['camera_cells']['x'] + args.dx)
        loc['camera_cells']['y'] = max(0, loc['camera_cells']['y'] + args.dy)
        if 'tile' in loc:
            loc['tile']['x'] += args.dx
            loc['tile']['y'] += args.dy
    for trigger in doc.get('triggers', []):
        trigger['x'] += args.dx
        trigger['y'] += args.dy
    save_table(doc, args.table)

    mp_shifted = 0
    if project is not None:
        mp_path = source / project.manifest['map_progress']
        mp = load_json(mp_path)
        if mp.get('schema') != 3:
            raise SystemExit(f'{mp_path}: unsupported map_progress schema {mp.get("schema")}')
        for rule in mp.get('maps', {}).get(map_name, []):
            if 'x' in rule and 'y' in rule:
                rule['x'] += args.dx
                rule['y'] += args.dy
                mp_shifted += 1
            for cell in rule.get('cells', []):
                cell[0] += args.dx
                cell[1] += args.dy
                mp_shifted += 1
            if 'rect' in rule:
                rule['rect'][0] += args.dx
                rule['rect'][1] += args.dy
                mp_shifted += 1
        if mp_shifted:
            save_table(mp, mp_path)

    for path, data in event_files.items():
        path.write_bytes(data)

    field_shifted = 0
    field_path = source / 'documents' / 'json' / 'field.json'
    if not args.table_only and field_path.is_file():
        fld = load_json(field_path)
        if fld.get('schema') != 4:
            raise SystemExit(f'{field_path}: unsupported field schema {fld.get("schema")}')
        for obj in fld.get('maps', {}).get(map_name, {}).get('objects', []):
            obj['x'] += args.dx * 32
            obj['y'] += args.dy * 32
            field_shifted += 1
        if field_shifted:
            save_table(fld, field_path)

    dec_shifted = 0
    dec_path = source / 'documents' / 'json' / 'decorations.json'
    if not args.table_only and dec_path.is_file():
        dec = load_json(dec_path)
        for obj in dec.get('objects', []):
            if obj.get('map') == map_name:
                obj['x'] += args.dx * 32
                obj['y'] += args.dy * 32
                dec_shifted += 1
        if dec_shifted:
            save_table(dec, dec_path)

    print(
        f"Shifted {len(doc['locations'])} overworld locations, {len(doc.get('triggers', []))} triggers, "
        f"{mp_shifted} map_progress cells, {trigger_shifted} map triggers, {field_shifted} field objects, "
        f"{dec_shifted} decorations "
        f"by dx={args.dx}, dy={args.dy}"
    )


def main():
    parser = argparse.ArgumentParser(description='Manage overworld_locations.json')
    parser.add_argument('--table', type=Path, default=TABLE_PATH)
    sub = parser.add_subparsers(dest='command', required=True)

    p_list = sub.add_parser('list', help='List all overworld locations')
    p_list.set_defaults(func=cmd_list)

    p_add = sub.add_parser('add', help='Add a new overworld location')
    p_add.add_argument('--name', required=True)
    p_add.add_argument('--gx', type=int, required=True, help='Entry grid X')
    p_add.add_argument('--gy', type=int, required=True, help='Entry grid Y')
    p_add.add_argument('--visual', type=int, default=None)
    p_add.add_argument('--direction', type=int, default=1, help='0 north, 1 south, 2 west, 3 east')
    p_add.add_argument('--tile-x', type=int, default=None)
    p_add.add_argument('--tile-y', type=int, default=None)
    p_add.add_argument('--block', type=int, default=None)
    p_add.add_argument('--passage', choices=PASSAGES, default=None)
    p_add.set_defaults(func=cmd_add)

    p_move = sub.add_parser('move', help='Move an existing overworld location')
    p_move.add_argument('--visual', type=int, default=None)
    p_move.add_argument('--name', default=None)
    p_move.add_argument('--gx', type=int, required=True)
    p_move.add_argument('--gy', type=int, required=True)
    p_move.set_defaults(func=cmd_move)

    p_shift = sub.add_parser('shift', help='Shift all overworld locations and related tables when expanding the map')
    p_shift.add_argument('--dx', type=int, default=0)
    p_shift.add_argument('--dy', type=int, default=0)
    p_shift.add_argument('--table-only', action='store_true', help='Only shift overworld_locations.json')
    p_shift.set_defaults(func=cmd_shift)

    args = parser.parse_args()
    args.func(args)


if __name__ == '__main__':
    main()
