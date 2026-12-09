"""Compile editable scene and indexed-image sources into resource bytes."""
import json
import struct
from pathlib import Path
from asset_attributes import encode_cell
from map_catalog import load as load_map_catalog
from palette import pack

ROOT = Path(__file__).resolve().parents[1]
# Expanded semantic passage workspace (supports larger overworld maps such as 72x66 / 72x72).
WORLD_PASSAGE_CELLS = 8192
# Facing names in walking order; the standing pose of a facing is its index times four.
DIRECTIONS = ('north', 'south', 'west', 'east')


def read_json(path):
    return json.loads(path.read_text(encoding='utf-8'))


def write_json(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')


def indexed_image(width, height, colors=None):
    from PIL import Image
    image = Image.new('P', (width, height))
    palette = colors or [[i * 17] * 3 for i in range(16)]
    image.putpalette([v for color in palette for v in color] + [0] * (768 - len(palette) * 3))
    return image


def unpack_tiles(data, columns=16, colors=None):
    if not data or len(data) % 32:
        raise ValueError('Tile stream must contain complete 8x8, 4-bit tiles')
    count = len(data) // 32
    image = indexed_image(columns * 8, ((count + columns - 1) // columns) * 8, colors)
    pixels = image.load()
    for tile in range(count):
        for y in range(8):
            for x in range(8):
                value = data[tile * 32 + y * 4 + x // 2]
                pixels[tile % columns * 8 + x, tile // columns * 8 + y] = (value & 15) if x & 1 else value >> 4
    return image


def open_indices(path, size):
    from PIL import Image
    image = Image.open(path)
    image.load()
    if image.mode != 'P' or image.size != tuple(size):
        raise ValueError(f'{path}: expected indexed PNG, size {size}, got {image.mode} {image.size}')
    if max(image.tobytes()) > 15:
        raise ValueError(f'{path}: pixel indices must stay in 0..15')
    return image


def pack_tiles(image, count, columns=16):
    pixels = image.load()
    data = bytearray()
    for tile in range(count):
        for y in range(8):
            for x in range(0, 8, 2):
                sx, sy = tile % columns * 8 + x, tile // columns * 8 + y
                data.append((pixels[sx, sy] << 4) | pixels[sx + 1, sy])
    return bytes(data)


def decode_tiles(data, count):
    """Expand packed 4bpp tiles into one palette-index byte per pixel."""
    if len(data) != count * 32:
        raise ValueError('Packed tile bank length does not match its tile count')
    result = bytearray(count * 64)
    for tile in range(count):
        for y in range(8):
            for x in range(8):
                packed = data[tile * 32 + y * 4 + x // 2]
                result[tile * 64 + y * 8 + x] = packed & 15 if x & 1 else packed >> 4
    return bytes(result)


def pack_atlas(image, count, columns=16):
    """Compile one indexed tile sheet into the versioned TTAT container."""
    return struct.pack('<4sHHIHH', b'TTAT', 1, 16, count, columns, 0) + decode_tiles(
        pack_tiles(image, count, columns), count)



def byte_grid(grid, width, height):
    if len(grid) != height or any(len(row) != width for row in grid):
        raise ValueError('Scene grid dimensions disagree with width/height')
    return bytes(value for row in grid for value in row)


def passage_grid(grid, width, height):
    from story_schema import terrain_passage
    if len(grid) != height or any(len(row) != width for row in grid):
        raise ValueError('Scene passage grid dimensions disagree with width/height')
    return bytes(terrain_passage(value) for row in grid for value in row)


def scene_dimensions(data, source):
    width, height = data['width'], data['height']
    if data['schema'] != 4:
        raise ValueError(f'{source}/scene.json/schema: unsupported scene schema')
    for name,value in (('width',width),('height',height)):
        if type(value) is not int or not 1<=value<=255:
            raise ValueError(f'{source}/scene.json/{name}: expected integer in 1..255')
    if width*height>WORLD_PASSAGE_CELLS:
        raise ValueError(f'{source}/scene.json/dimensions: exceeds semantic {WORLD_PASSAGE_CELLS}-cell workspace')
    return width, height


def scene_trigger_inputs(data, source):
    width, height = scene_dimensions(data, source)
    return bytes((width, height)), passage_grid(data['passage'], width, height)


def scene_direction(entry, source):
    direction = entry.get('direction')
    if direction not in DIRECTIONS:
        raise ValueError(f'{source}: entry direction must be one of {DIRECTIONS}, got {direction!r}')
    return DIRECTIONS.index(direction)


def _pack_scene_metadata(data, dimensions, entry, camera_cells):
    """Width, height, camera cell, entry cell in pixels, facing and its standing pose."""
    metadata = bytearray(12)
    metadata[0:2] = dimensions
    metadata[4:6] = bytes((camera_cells['x'], camera_cells['y']))
    metadata[6:10] = struct.pack('>HH', entry['x'], entry['y'])
    direction = scene_direction(entry, 'scene entry')
    metadata[10:12] = bytes((direction, direction * 4))
    return bytes(metadata)


def _apply_location_tiles(data, locations, triggers, source_name):
    width, height = data['width'], data['height']
    layout = [list(row) for row in data['layout']]
    passage = [list(row) for row in data['passage']]
    from story_schema import PASSAGES
    entries = [loc['tile'] for loc in locations if loc.get('tile') is not None] + list(triggers)
    seen_coords = set()
    for tile in entries:
        x, y = tile['x'], tile['y']
        if not (0 <= x < width and 0 <= y < height):
            raise ValueError(f'{source_name}: tile override ({x},{y}) outside {width}x{height}')
        if (x, y) in seen_coords:
            raise ValueError(f'{source_name}: duplicate tile override at ({x},{y})')
        seen_coords.add((x, y))
        if 'block' in tile:
            layout[y][x] = tile['block']
        if 'passage' in tile:
            if tile['passage'] not in PASSAGES:
                raise ValueError(f'{source_name}: unknown tile passage {tile["passage"]!r}')
            passage[y][x] = tile['passage']
    patched = dict(data)
    patched['layout'] = layout
    patched['passage'] = passage
    return patched


def _load_overworld_locations(scenes_dir):
    table_path = scenes_dir / 'overworld_locations.json'
    if not table_path.exists():
        return None
    doc = read_json(table_path)
    if doc.get('schema') != 2:
        raise ValueError(f'{table_path}: unsupported overworld_locations schema')
    catalog = load_map_catalog(scenes_dir.parent)
    map_name = doc['map']
    map_id = catalog.map_id(map_name)
    base_record = catalog.scene(doc['base_scene'])
    if base_record.map_name != map_name:
        raise ValueError(f'{table_path}: base scene {doc["base_scene"]!r} belongs to {base_record.map_name!r}')
    base_name = f'{map_id:04X}_{base_record.visual:04X}'
    base_dir = scenes_dir / base_name
    if not base_dir.is_dir():
        raise ValueError(f'{table_path}: missing base_scene {base_name}')
    locations = doc['locations']
    if not isinstance(locations, list) or not locations:
        raise ValueError(f'{table_path}: locations must be a non-empty list')
    seen = set()
    seen_names = set()
    for loc in locations:
        record = catalog.scene(loc.get('name'))
        if record.map_name != map_name:
            raise ValueError(f'{table_path}: location {loc.get("name")!r} belongs to {record.map_name!r}')
        loc['visual'] = record.visual
        vis = record.visual
        if vis in seen:
            raise ValueError(f'{table_path}: duplicate visual {vis!r}')
        seen.add(vis)
        loc_name = loc.get('name')
        if not isinstance(loc_name, str) or not loc_name or loc_name in seen_names:
            raise ValueError(f'{table_path}: invalid or duplicate location name {loc_name!r}')
        seen_names.add(loc_name)
        scene_direction(loc['entry'], f'{table_path}: location {loc_name}')
        derived_name = f'{map_id:04X}_{vis:04X}'
        if derived_name != base_name and (scenes_dir / derived_name).exists():
            raise ValueError(f'{table_path}: redundant derived scene directory {derived_name} still exists')
    triggers = doc.get('triggers', [])
    if not isinstance(triggers, list):
        raise ValueError(f'{table_path}: triggers must be a list')
    return map_id, base_name, base_dir, locations, triggers, table_path


def compile_scene(source, data=None):
    if data is None:
        data = read_json(source / 'scene.json')
    dimensions, passage = scene_trigger_inputs(data, source)
    width, height = dimensions
    metadata = _pack_scene_metadata(data, dimensions, data['entry'], data['camera_cells'])
    count, columns = data['tile_count'], data['tile_sheet_columns']
    image = open_indices(source / data['tile_sheet'], (columns * 8, ((count + columns - 1) // columns) * 8))
    blocks = bytearray()
    cells = data['blocks']
    if not isinstance(cells, list) or not cells or len(cells) % 16:
        raise ValueError('Blocks are groups of sixteen cells')
    for index, part in enumerate(cells):
        if not isinstance(part, dict) or set(part) != {'tile', 'palette_bank', 'flip_x', 'flip_y', 'foreground'}:
            raise ValueError(f'blocks/{index}: a cell is tile, palette_bank, flip_x, flip_y, foreground')
        tile, palette = part['tile'], part['palette_bank']
        if any(type(part[flag]) is not bool for flag in ('flip_x', 'flip_y', 'foreground')):
            raise ValueError(f'blocks/{index}: cell flags are booleans')
        # Unused block definitions may refer outside this scene's tile
        # bank. Preserve them, but validate every block used by the map.
        if tile is None:
            tile = -512
        if type(tile) is not int or not 0 <= tile + 512 <= 2047 or type(palette) is not int or not 0 <= palette < 4:
            raise ValueError('Block tile/palette reference out of range')
        value = tile + 512 | palette << 13
        value |= 0x800 if part['flip_x'] else 0
        value |= 0x1000 if part['flip_y'] else 0
        value |= 0x8000 if part['foreground'] else 0
        blocks.extend(struct.pack('>H', value))
    palette = data['palette']
    if not isinstance(palette, list) or len(palette) != 64:
        raise ValueError('Scene needs four 16-color palette banks')
    # The source states each color as RGB; the compiled palette stores 0xRRGGBB entries.
    words = [pack(color, f'palette/{index}') for index, color in enumerate(palette)]
    layout = byte_grid(data['layout'], width, height)
    if any(block * 16 >= len(cells) for block in layout):
        raise ValueError('Layout block reference out of range')
    for block in set(layout):
        if any(part['tile'] is not None and not 0 <= part['tile'] < count for part in cells[block * 16:block * 16 + 16]):
            raise ValueError('A used block refers outside the scene tile bank')
    return {'metadata.bin': metadata, 'palette.bin': struct.pack('>64I', *words),
            'layout.bin': layout, 'passage.bin': passage,
            'tiles.bin': pack_tiles(image, count, columns), 'blocks.bin': bytes(blocks)}


def scene_bundle(files, prefix):
    """Merge one compiled scene into the versioned TTSC container."""
    metadata = files[prefix + 'metadata.bin']
    if len(metadata) != 12:
        raise ValueError(f'{prefix}metadata.bin: invalid scene metadata')
    width, height = metadata[0], metadata[1]
    layout = files[prefix + 'layout.bin']
    passage = files[prefix + 'passage.bin']
    blocks = files[prefix + 'blocks.bin']
    tiles = files[prefix + 'tiles.bin']
    palette = files[prefix + 'palette.bin']
    cell_count = width * height * 16
    if len(layout) != width * height or len(passage) != width * height or len(blocks) % 32:
        raise ValueError(f'{prefix}: scene grids disagree with their dimensions')
    if any(value > 2 for value in passage):
        raise ValueError(f'{prefix}: invalid semantic passage value')
    if len(palette) != 64 * 4 or len(tiles) % 32:
        raise ValueError(f'{prefix}: scene palette or tile bank has an invalid length')
    tile_count = len(tiles) // 32
    cells = bytearray()
    for cy in range(height * 4):
        for cx in range(width * 4):
            block = layout[(cy // 4) * width + cx // 4]
            if (block + 1) * 32 > len(blocks):
                raise ValueError(f'{prefix}: block reference out of range')
            part = (cy % 4) * 4 + (cx % 4)
            at = block * 32 + part * 2
            attr = (blocks[at] << 8) | blocks[at + 1]
            encoded_tile = attr & 2047
            tile = 0xFFFF if encoded_tile < 512 else encoded_tile - 512
            if tile != 0xFFFF and tile >= tile_count:
                raise ValueError(f'{prefix}: tile reference out of range')
            flags = (1 if attr & 0x800 else 0) | (2 if attr & 0x1000 else 0) | (
                4 if attr & 0x8000 else 0)
            cells.extend(struct.pack('<HBB', tile, (attr >> 13) & 3, flags))
    colors = b''.join(struct.pack('<I', int.from_bytes(palette[i * 4:i * 4 + 4], 'big')) for i in range(64))
    camera_x = metadata[4] - 256 if metadata[4] >= 128 else metadata[4]
    camera_y = metadata[5] - 256 if metadata[5] >= 128 else metadata[5]
    header = struct.pack('<4sHHHHhhHHBBHHHII', b'TTSC', 2, 36, width, height, camera_x, camera_y,
                         int.from_bytes(metadata[6:8], 'big'), int.from_bytes(metadata[8:10], 'big'),
                         metadata[10], metadata[11], tile_count, 64, 0, cell_count, len(passage))
    return header + colors + passage + bytes(cells) + decode_tiles(tiles, tile_count)


def finalize_scene_assets(files):
    """Publish versioned scene containers and drop the legacy six-file layout."""
    prefixes = sorted({name.rsplit('/', 1)[0] + '/' for name in files
                       if name.startswith('assets/scenes/') and name.endswith('/metadata.bin')})
    for prefix in prefixes:
        files[prefix + 'scene.ttsc'] = scene_bundle(files, prefix)
        for name in ('metadata.bin', 'layout.bin', 'passage.bin', 'tiles.bin', 'blocks.bin', 'palette.bin'):
            del files[prefix + name]


def scene_trigger_entries(source):
    scenes_dir = source / 'scenes'
    overworld = _load_overworld_locations(scenes_dir)
    overworld_base = overworld[1] if overworld else None
    for scene in sorted(scenes_dir.iterdir()):
        if not scene.is_dir() or scene.name == overworld_base:
            continue
        data = read_json(scene / 'scene.json')
        dimensions, attributes = scene_trigger_inputs(data, scene)
        yield f'assets/scenes/{scene.name}', dimensions, attributes
    if overworld:
        map_id, _, base_dir, locations, triggers, table_path = overworld
        base_data = _apply_location_tiles(read_json(base_dir / 'scene.json'), locations, triggers, table_path)
        dimensions, attributes = scene_trigger_inputs(base_data, base_dir)
        for loc in locations:
            yield f'assets/scenes/{map_id:04X}_{loc["visual"]:04X}', dimensions, attributes


def compiled_files(source):
    scenes_dir = source / 'scenes'
    overworld = _load_overworld_locations(scenes_dir)
    overworld_base = overworld[1] if overworld else None
    for scene in sorted(scenes_dir.iterdir()):
        if not scene.is_dir() or scene.name == overworld_base:
            continue
        for name, data in compile_scene(scene).items():
            yield f'scenes/{scene.name}/{name}', data
    if overworld:
        map_id, _, base_dir, locations, triggers, table_path = overworld
        base_data = _apply_location_tiles(read_json(base_dir / 'scene.json'), locations, triggers, table_path)
        dimensions, _ = scene_trigger_inputs(base_data, base_dir)
        compiled_base = compile_scene(base_dir, base_data)
        for loc in locations:
            scene_name = f'{map_id:04X}_{loc["visual"]:04X}'
            metadata = _pack_scene_metadata(base_data, dimensions, loc['entry'], loc['camera_cells'])
            for name, payload in compiled_base.items():
                yield f'scenes/{scene_name}/{name}', metadata if name == 'metadata.bin' else payload
    for path in sorted((source / 'actors').glob('*.png')):
        image = open_indices(path, (128, 128))
        pixels, data = image.load(), bytearray()
        for frame in range(16):
            for tile in range(16):
                for y in range(8):
                    for x in range(0, 8, 2):
                        sx, sy = frame % 4 * 32 + tile // 4 * 8 + x, frame // 4 * 32 + tile % 4 * 8 + y
                        data.append(pixels[sx, sy] << 4 | pixels[sx + 1, sy])
        yield f'source/world/sheets/{path.stem}.bin', bytes(data)
