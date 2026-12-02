"""Compile the baked world images into RGBA sprite banks: scenery frames, field sprite poses and
credits layouts. Every image keeps a palette place per pixel (see sprite_sheets), so scenery, field
sprites and credits follow their live palettes exactly like the tiles they replace.

usage: world_art.py <editable_assets>   (validate the manifests against the world tables)
"""
import sys
from pathlib import Path

from character_runtime import Sprites
from resource_pipeline import read_json
from sprite_sheets import Images, Probe, manifest

FIELD_POSES = 12
# Poses 9..11 mirror poses 6..8: the walking frames that face the other way.
FIELD_MIRRORED = 3


def scenery_bank_map(banks):
    """Every map id and map group may belong to one bank only."""
    by_map, by_group = {}, {}
    for name, bank in banks.items():
        if ('maps' in bank) == ('map_group' in bank):
            raise ValueError(f'scenery bank {name}: state either maps or one map_group')
        for map_id in bank.get('maps', []):
            if type(map_id) is not int or not 0 <= map_id <= 65535 or map_id in by_map:
                raise ValueError(f'scenery bank {name}: invalid or repeated map {map_id!r}')
            by_map[map_id] = name
        group = bank.get('map_group')
        if group is not None:
            if type(group) is not int or not 0 <= group <= 255 or group in by_group:
                raise ValueError(f'scenery bank {name}: invalid or repeated map_group {group!r}')
            by_group[group] = name
    return by_map, by_group


def compile_scenery(source, decorations):
    folder = source / 'graphics' / 'scenery'
    banks = manifest(folder, 'scenery', 'banks', 1)['banks']
    scenery_bank_map(banks)
    sprites = Sprites('assets/scenery/sprites')
    images = Images()
    table = []
    for name, bank in banks.items():
        frames = bank['frames']
        if not frames:
            raise ValueError(f'scenery bank {name}: no frames')
        for frame, entry in frames.items():
            if not frame.isdigit():
                raise ValueError(f'scenery bank {name}: frame ids are numbers')
            sprites.frames[f'{name}/{frame}'] = {'parts': images.frame(sprites, folder / name, entry, f'scenery {name}/{frame}', False)}
        record = {'name': name, 'frames': sorted((int(frame) for frame in frames))}
        if 'map_group' in bank:
            record['map_group'] = bank['map_group']
        else:
            record['maps'] = sorted(bank['maps'])
        table.append(record)
    decorations['banks'] = table
    decorations['sprites'] = sprites.prefix + '.json'
    return sprites.finish()


def check_field_graphics(field, arts):
    """Each map loads at most one art into each of the three banks its actors draw from."""
    for map_id, scene in field['maps'].items():
        seen = set()
        for graphic in scene['graphics']:
            if set(graphic) != {'art', 'bank'} or graphic['art'] not in arts:
                raise ValueError(f'original_field.json/maps/{map_id}/graphics: expected an art of the field manifest and its bank')
            if type(graphic['bank']) is not int or not 0 <= graphic['bank'] < 3 or graphic['bank'] in seen:
                raise ValueError(f'original_field.json/maps/{map_id}/graphics: three banks 0..2, one art each')
            seen.add(graphic['bank'])


def compile_field(source, field):
    folder = source / 'graphics' / 'field'
    arts = manifest(folder, 'field sprite', 'arts', 1)['arts']
    sprites = Sprites('assets/field/sprites')
    images = Images()
    for art, entry in arts.items():
        poses = entry['poses']
        if len(poses) != FIELD_POSES:
            raise ValueError(f'field art {art}: expected {FIELD_POSES} poses')
        for index, pose in enumerate(poses):
            if (index >= FIELD_POSES - FIELD_MIRRORED) != bool(pose.get('flip_x', False)):
                raise ValueError(f'field art {art}: only the last {FIELD_MIRRORED} poses are mirrored')
            sprites.frames[f'{art}/{index}'] = {
                'parts': images.frame(sprites, folder / art, pose, f'field {art}/pose {index}', False, pose.get('flip_x', False))}
    check_field_graphics(field, arts)
    field['sprites'] = sprites.prefix + '.json'
    return sprites.finish()


def compile_credits(source, credits):
    folder = source / 'graphics' / 'credits'
    entries = manifest(folder, 'credits', 'images', 1)['images']
    wanted = {'background', 'ending', *(f'card-{index}' for index in range(7))}
    if set(entries) != wanted or set(credits['cards']) != {f'card-{index}' for index in range(7)}:
        raise ValueError(f'{folder / "manifest.json"}: expected a background, seven cards and the ending image')
    sprites = Sprites('assets/credits/sprites')
    images = Images()
    for name, entry in entries.items():
        sprites.frames[name] = images.layer(sprites, folder, entry, f'credits {name}', entry.get('x', 0), entry.get('y', 0))
    credits['sprites'] = sprites.prefix + '.json'
    return sprites.finish()


def compile_single_images(source, folder_name, key, prefix):
    """A set of whole images (no pieces), each one frame of its own bank: {name: {file, x, y}}."""
    folder = source / 'graphics' / folder_name
    entries = manifest(folder, folder_name, key, 1)[key]
    if not entries:
        raise ValueError(f'{folder / "manifest.json"}: no images')
    sprites = Sprites(prefix)
    images = Images()
    for name, entry in entries.items():
        sprites.frames[name] = images.layer(sprites, folder, entry, f'{folder_name} {name}', entry.get('x', 0), entry.get('y', 0))
    return sprites.finish()


def compile_world_art(source, documents):
    files = {}
    files.update(compile_scenery(source, documents['original_decorations.json']))
    files.update(compile_field(source, documents['original_field.json']))
    files.update(compile_credits(source, documents['original_credits.json']))
    files.update(compile_single_images(source, 'overlays', 'overlays', 'assets/overlays/sprites'))
    files.update(compile_single_images(source, 'reactions', 'shapes', 'assets/reactions/sprites'))
    files.update(compile_single_images(source, 'treasure', 'containers', 'assets/treasure/sprites'))
    return files


def validate_world_art(source, documents):
    images = Images()
    folder = source / 'graphics' / 'scenery'
    banks = manifest(folder, 'scenery', 'banks', 1)['banks']
    scenery_bank_map(banks)
    # The screen overlay cycles frames 63..66; an event may turn it on only on a map whose bank holds them.
    if not {'63', '64', '65', '66'} <= {frame for bank in banks.values() for frame in bank['frames']}:
        raise ValueError(f'{folder / "manifest.json"}: the screen overlay frames 63..66 have no image')
    for name, bank in banks.items():
        if not bank['frames']:
            raise ValueError(f'scenery bank {name}: no frames')
        for frame, entry in bank['frames'].items():
            if not frame.isdigit():
                raise ValueError(f'scenery bank {name}: frame ids are numbers')
            images.frame(Probe(), folder / name, entry, f'scenery {name}/{frame}', False)
    folder = source / 'graphics' / 'field'
    arts = manifest(folder, 'field sprite', 'arts', 1)['arts']
    for art, entry in arts.items():
        poses = entry['poses']
        if len(poses) != FIELD_POSES:
            raise ValueError(f'field art {art}: expected {FIELD_POSES} poses')
        for index, pose in enumerate(poses):
            if (index >= FIELD_POSES - FIELD_MIRRORED) != bool(pose.get('flip_x', False)):
                raise ValueError(f'field art {art}: only the last {FIELD_MIRRORED} poses are mirrored')
            images.frame(Probe(), folder / art, pose, f'field {art}/pose {index}', False, pose.get('flip_x', False))
    check_field_graphics(documents['original_field.json'], arts)
    folder = source / 'graphics' / 'credits'
    entries = manifest(folder, 'credits', 'images', 1)['images']
    for name, entry in entries.items():
        images.layer(Probe(), folder, entry, f'credits {name}', entry.get('x', 0), entry.get('y', 0))
    for folder_name, key, wanted in (('overlays', 'overlays', {'door', 'exit'}), ('reactions', 'shapes', {str(shape) for shape in range(10)}),
                                     ('treasure', 'containers', {'closed', 'open'})):
        folder = source / 'graphics' / folder_name
        entries = manifest(folder, folder_name, key, 1)[key]
        if set(entries) != wanted:
            raise ValueError(f'{folder / "manifest.json"}: expected images {sorted(wanted)}')
        for name, entry in entries.items():
            images.layer(Probe(), folder, entry, f'{folder_name} {name}', entry.get('x', 0), entry.get('y', 0))


if __name__ == '__main__':
    try:
        root = Path(sys.argv[1]).resolve()
        documents = {name: read_json(root / 'documents/json' / name) for name in (
            'original_decorations.json', 'original_field.json', 'original_credits.json')}
        validate_world_art(root, documents)
    except (OSError, ValueError, KeyError, TypeError) as error:
        sys.exit(f'{error}\n')
    print('world art manifests match the world tables')
