"""Compile authored true-colour NPC sheets into palette-free world sprites."""
import hashlib
import json
import re
from pathlib import Path


MANIFEST = 'npc_art/manifest.json'
FRAME_SIZE = 32
SHEET_SIZE = 128
FRAME_COUNT = 16
ROW_FIELDS = {
    'id', 'hex_id', 'name', 'file', 'layout', 'source_actor', 'source_graphic_id',
    'source_actor_sha256', 'output_sha256', 'source_actor_untouched', 'palette',
}


def _digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def _inside(root, relative, location):
    if not isinstance(relative, str) or Path(relative).as_posix() != relative or '..' in Path(relative).parts:
        raise ValueError(f'{location}: expected a canonical relative path')
    path = (root / relative).resolve()
    if not path.is_relative_to(root.resolve()):
        raise ValueError(f'{location}: path escapes its source root')
    return path


def _colour(value, location):
    if not isinstance(value, str) or not re.fullmatch(r'#[0-9A-Fa-f]{6}', value):
        raise ValueError(f'{location}: expected #RRGGBB palette colour')
    return tuple(int(value[index:index + 2], 16) for index in (1, 3, 5))


def read_manifest(source):
    """Validate authored NPC declarations and their source/output identities."""
    source = Path(source)
    manifest_path = source / MANIFEST
    if not manifest_path.is_file():
        raise ValueError(f'{MANIFEST}: missing authored NPC art manifest')
    manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
    if not isinstance(manifest, dict) or set(manifest) != {'schema', 'npcs'} or manifest['schema'] != 1:
        raise ValueError(f'{MANIFEST}: invalid authored NPC art manifest')
    rows = manifest['npcs']
    if not isinstance(rows, list) or not rows:
        raise ValueError(f'{MANIFEST}/npcs: expected a non-empty list')
    layouts = json.loads((source / 'world_layouts.json').read_text(encoding='utf-8'))
    profiles = layouts.get('profiles', {}) if isinstance(layouts, dict) else {}
    identities, files = set(), set()
    for index, row in enumerate(rows):
        location = f'{MANIFEST}/npcs/{index}'
        if not isinstance(row, dict) or set(row) != ROW_FIELDS:
            raise ValueError(f'{location}: authored NPC fields mismatch')
        identity = row['id']
        if type(identity) is not int or not 1 <= identity <= 255:
            raise ValueError(f'{location}/id: expected integer in 1..255')
        hex_id = f'{identity:02X}'
        if row['hex_id'] != hex_id or identity in identities:
            raise ValueError(f'{location}/hex_id: invalid or duplicate NPC identity')
        identities.add(identity)
        if not isinstance(row['name'], str) or not row['name']:
            raise ValueError(f'{location}/name: expected a non-empty name')
        if row['file'] != f'{hex_id}/world.png' or row['file'] in files:
            raise ValueError(f'{location}/file: expected {hex_id}/world.png without duplicates')
        files.add(row['file'])
        if row['layout'] not in profiles:
            raise ValueError(f'{location}/layout: unknown NPC layout')
        source_actor = row['source_actor']
        if not isinstance(source_actor, str) or not re.fullmatch(r'actors/[0-9A-Fa-f]{2}\.png', source_actor):
            raise ValueError(f'{location}/source_actor: expected an actor PNG path')
        graphic_id = row['source_graphic_id']
        if type(graphic_id) is not int or not 1 <= graphic_id <= 255 or int(Path(source_actor).stem, 16) != graphic_id:
            raise ValueError(f'{location}/source_graphic_id: does not match the source actor')
        for field in ('source_actor_sha256', 'output_sha256'):
            if not isinstance(row[field], str) or not re.fullmatch(r'[0-9a-f]{64}', row[field]):
                raise ValueError(f'{location}/{field}: expected a SHA256 digest')
        if row['source_actor_untouched'] is not True:
            raise ValueError(f'{location}/source_actor_untouched: must be true')
        palette = row['palette']
        if not isinstance(palette, dict) or not palette:
            raise ValueError(f'{location}/palette: expected named source indices')
        for key, value in palette.items():
            if not isinstance(key, str) or not re.fullmatch(r'[1-9]|1[0-5]', key):
                raise ValueError(f'{location}/palette/{key}: expected a source index in 1..15')
            _colour(value, f'{location}/palette/{key}')
        _inside(source, source_actor, f'{location}/source_actor')
        _inside(source / 'npc_art', row['file'], f'{location}/file')
    return manifest


def _validated_sheet(source, row, location):
    from PIL import Image

    source_path = _inside(source, row['source_actor'], f'{location}/source_actor')
    output_path = _inside(source / 'npc_art', row['file'], f'{location}/file')
    if not source_path.is_file() or not output_path.is_file():
        raise ValueError(f'{location}: missing source actor or authored output')
    if _digest(source_path) != row['source_actor_sha256']:
        raise ValueError(f'{location}/source_actor_sha256: source actor changed')
    if _digest(output_path) != row['output_sha256']:
        raise ValueError(f'{location}/output_sha256: authored output changed')
    with Image.open(source_path) as loaded:
        if loaded.format != 'PNG' or loaded.mode != 'P' or loaded.size != (SHEET_SIZE, SHEET_SIZE):
            raise ValueError(f'{location}/source_actor: expected a 128x128 indexed PNG')
        indices = loaded.tobytes()
    if max(indices) > 15:
        raise ValueError(f'{location}/source_actor: pixel indices must stay in 0..15')
    with Image.open(output_path) as loaded:
        if loaded.format != 'PNG' or loaded.mode != 'RGBA' or loaded.size != (SHEET_SIZE, SHEET_SIZE):
            raise ValueError(f'{location}/file: expected a 128x128 true-colour RGBA PNG')
        image = loaded.copy()
    palette = {int(key): _colour(value, f'{location}/palette/{key}') for key, value in row['palette'].items()}
    pixels = image.tobytes()
    for offset, index in enumerate(indices):
        red, green, blue, alpha = pixels[offset * 4:offset * 4 + 4]
        if index == 0:
            if alpha != 0:
                raise ValueError(f'{location}/file: source index 0 must remain transparent')
            continue
        if index not in palette or alpha != 255 or (red, green, blue) != palette[index]:
            raise ValueError(f'{location}/file: authored colour does not match its source index palette')
    return image


def compile_npc_art(source):
    """Slice each validated 4x4 sheet into sixteen pure RGBA world frames."""
    from character_runtime import Sprites, frame_pixels

    source = Path(source)
    manifest = read_manifest(source)
    products = {}
    for index, row in enumerate(manifest['npcs']):
        location = f'{MANIFEST}/npcs/{index}'
        legacy = source / 'actors' / f"{row['hex_id']}.png"
        if legacy.exists():
            raise ValueError(f'{location}: authored NPC {row["id"]} conflicts with a legacy actor sheet')
        image = _validated_sheet(source, row, location)
        sprites = Sprites(f"npcs/{row['hex_id']}/world")
        for frame in range(FRAME_COUNT):
            left = frame % 4 * FRAME_SIZE
            top = frame // 4 * FRAME_SIZE
            tile = image.crop((left, top, left + FRAME_SIZE, top + FRAME_SIZE))
            sprites.frames[str(frame)] = {
                'parts': [sprites.image(FRAME_SIZE, FRAME_SIZE, frame_pixels(tile))]
            }
        for name, data in sprites.finish(omit_bindings=True).items():
            if name in products:
                raise ValueError(f'{location}: duplicate authored NPC output {name}')
            products[name] = data
    return products
