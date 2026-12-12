"""Compile editable scene and indexed-image sources into resource bytes."""
import json
import re
import struct
from array import array
from pathlib import Path
from asset_attributes import encode_cell
from map_catalog import load as load_map_catalog
from palette import pack

ROOT = Path(__file__).resolve().parents[1]
# TTSC stores entry pixels as unsigned 16-bit coordinates and each map cell is 32 pixels.
WORLD_MAX_SIDE_CELLS = (1 << 16) // 32
WORLD_PASSAGE_CELLS = 16384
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


def tile_indices(image, count, columns):
    """Copy an indexed tile sheet into one byte per pixel without a bit-packed round trip."""
    width, height = columns * 8, ((count + columns - 1) // columns) * 8
    pixels = image.tobytes()
    rows = [pixels[y * width:(y + 1) * width] for y in range(height)]
    result = bytearray(count * 64)
    for tile in range(count):
        x, y = tile % columns * 8, tile // columns * 8
        for row in range(8):
            offset = (tile * 8 + row) * 8
            result[offset:offset + 8] = rows[y + row][x:x + 8]
    return bytes(result)


def pack_atlas(image, count, columns=16):
    """Compile one indexed tile sheet into the versioned TTAT container."""
    return atlas_from_indices(decode_tiles(pack_tiles(image, count, columns), count), count, columns)


def atlas_from_indices(indices, count, columns=16):
    """Wrap one byte-per-pixel tile bank in the versioned TTAT container."""
    if len(indices) != count * 64:
        raise ValueError('Indexed tile bank length does not match its tile count')
    return struct.pack('<4sHHIHH', b'TTAT', 1, 16, count, columns, 0) + bytes(indices)



def byte_grid(grid, width, height):
    if len(grid) != height or any(len(row) != width for row in grid):
        raise ValueError('Scene grid dimensions disagree with width/height')
    return bytes(value for row in grid for value in row)


def passage_grid(grid, width, height):
    from story_schema import terrain_passage
    if len(grid) != height or any(len(row) != width for row in grid):
        raise ValueError('Scene passage grid dimensions disagree with width/height')
    return bytes(terrain_passage(value) for row in grid for value in row)


def validate_scene_extent(width, height, location):
    for name, value in (('width', width), ('height', height)):
        if type(value) is not int or not 1 <= value <= WORLD_MAX_SIDE_CELLS:
            raise ValueError(f'{location}/{name}: expected integer in 1..{WORLD_MAX_SIDE_CELLS}')
    if width * height > WORLD_PASSAGE_CELLS:
        raise ValueError(f'{location}/dimensions: exceeds {WORLD_PASSAGE_CELLS}-cell map budget')
    return width, height


def scene_dimensions(data, source):
    if data['schema'] != 4:
        raise ValueError(f'{source}/scene.json/schema: unsupported scene schema')
    return validate_scene_extent(data['width'], data['height'], f'{source}/scene.json')


def scene_direction(entry, source):
    direction = entry.get('direction')
    if direction not in DIRECTIONS:
        raise ValueError(f'{source}: entry direction must be one of {DIRECTIONS}, got {direction!r}')
    return DIRECTIONS.index(direction)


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


class SceneAsset:
    """A scene compiled into structured grids and cell records.

    The versioned TTSC container is written directly from this record; no
    intermediate VDP word, block byte table or packed 4bpp bank exists between
    the editable source and the runtime.
    """

    __slots__ = ('width', 'height', 'camera', 'entry', 'facing', 'pose',
                 'palette', 'layout', 'passage', 'tile_count', 'tiles', 'blocks')

    def __init__(self, width, height, camera, entry, facing, pose, palette, layout, passage,
                 tile_count, tiles, blocks):
        self.width = width
        self.height = height
        self.camera = camera
        self.entry = entry
        self.facing = facing
        self.pose = pose
        self.palette = palette
        self.layout = layout
        self.passage = passage
        self.tile_count = tile_count
        self.tiles = tiles
        self.blocks = blocks

    def derived(self, entry, camera_cells):
        """The same structure at another entrance of the same map."""
        facing = scene_direction(entry, 'derived scene entry')
        return SceneAsset(self.width, self.height, (camera_cells['x'], camera_cells['y']),
                          (entry['x'], entry['y']), facing, facing * 4, self.palette,
                          array('H', self.layout), self.passage, self.tile_count, self.tiles,
                          list(self.blocks))

    def cache_bytes(self):
        """Serialize the compiled structured record for the build-directory cache."""
        header = struct.pack('<8i6I', self.width, self.height, self.camera[0], self.camera[1],
                             self.entry[0], self.entry[1], self.facing, self.pose, self.tile_count,
                             len(self.palette), len(self.layout), len(self.passage),
                             len(self.blocks) // 16, len(self.tiles))
        palette = struct.pack(f'<{len(self.palette)}I', *self.palette)
        blocks = bytearray()
        for tile, bank, flip_x, flip_y, foreground in self.blocks:
            blocks.extend(struct.pack('<HBB', 0xFFFF if tile is None else tile, bank,
                                      (1 if flip_x else 0) | (2 if flip_y else 0) |
                                      (4 if foreground else 0)))
        return header + palette + self.layout.tobytes() + bytes(self.passage) + bytes(blocks) + bytes(self.tiles)

    @classmethod
    def from_cache_bytes(cls, data):
        header_size = struct.calcsize('<8i6I')
        width, height, cam_x, cam_y, entry_x, entry_y, facing, pose, tile_count, palette_count, \
            layout_count, passage_count, block_count, tiles_count = struct.unpack_from('<8i6I', data)
        offset = header_size
        palette = list(struct.unpack_from(f'<{palette_count}I', data, offset))
        offset += palette_count * 4
        layout = array('H')
        layout.frombytes(data[offset:offset + layout_count * 2])
        offset += layout_count * 2
        passage = data[offset:offset + passage_count]
        offset += passage_count
        blocks = []
        for _ in range(block_count * 16):
            tile, bank, flags = struct.unpack_from('<HBB', data, offset)
            offset += 4
            blocks.append((None if tile == 0xFFFF else tile, bank, bool(flags & 1), bool(flags & 2),
                           bool(flags & 4)))
        tiles = data[offset:offset + tiles_count]
        if (len(data) != offset + tiles_count or len(layout) != layout_count
                or len(passage) != passage_count or len(tiles) != tiles_count):
            raise ValueError('Corrupt scene cache record')
        return cls(width, height, (cam_x, cam_y), (entry_x, entry_y), facing, pose, palette,
                   layout, passage, tile_count, tiles, blocks)


def scene_tileset(data):
    name = data.get('tileset')
    if not isinstance(name, str) or re.fullmatch(r'[0-9a-f]{16}', name) is None:
        raise ValueError('scene.json/tileset: expected a sixteen-digit lowercase hex tileset name')
    return name


def compile_scene(source, data=None):
    if data is None:
        data = read_json(source / 'scene.json')
    width, height = scene_dimensions(data, source)
    passage = passage_grid(data['passage'], width, height)
    count, columns = data['tile_count'], data['tile_sheet_columns']
    image = open_indices(source.parent / 'tilesets' / (scene_tileset(data) + '.png'),
                         (columns * 8, ((count + columns - 1) // columns) * 8))
    blocks = []
    cells = data['blocks']
    if not isinstance(cells, list) or not cells or len(cells) % 16:
        raise ValueError('Blocks are groups of sixteen cells')
    for index, part in enumerate(cells):
        if not isinstance(part, dict) or set(part) != {'tile', 'palette_bank', 'flip_x', 'flip_y', 'foreground'}:
            raise ValueError(f'blocks/{index}: a cell is tile, palette_bank, flip_x, flip_y, foreground')
        tile, palette = part['tile'], part['palette_bank']
        if any(type(part[flag]) is not bool for flag in ('flip_x', 'flip_y', 'foreground')):
            raise ValueError(f'blocks/{index}: cell flags are booleans')
        # Unused block definitions may refer outside this scene's tile bank.
        # Preserve them, but validate every block used by the map.
        if tile is not None and (type(tile) is not int or not 0 <= tile <= 2047):
            raise ValueError('Block tile/palette reference out of range')
        if type(palette) is not int or not 0 <= palette < 256:
            raise ValueError('Block tile/palette reference out of range')
        blocks.append((tile, palette, part['flip_x'], part['flip_y'], part['foreground']))
    palette = data['palette']
    if not isinstance(palette, list) or not 64 <= len(palette) <= 4096 or len(palette) % 16:
        raise ValueError('Scene needs 4 to 256 complete 16-color palette banks')
    if any(cell[1] >= len(palette) // 16 for cell in blocks):
        raise ValueError('Block palette reference out of range')
    # The source states each color as RGB; the compiled palette stores 0xRRGGBB entries.
    words = [pack(color, f'palette/{index}') for index, color in enumerate(palette)]
    byte_grid(data['layout'], width, height)
    layout = array('H', (value for row in data['layout'] for value in row))
    if any(block * 16 >= len(cells) for block in layout):
        raise ValueError('Layout block reference out of range')
    for block in set(layout):
        if any(part['tile'] is not None and not 0 <= part['tile'] < count for part in cells[block * 16:block * 16 + 16]):
            raise ValueError('A used block refers outside the scene tile bank')
    direction = scene_direction(data['entry'], 'scene entry')
    return SceneAsset(width, height, (data['camera_cells']['x'], data['camera_cells']['y']),
                      (data['entry']['x'], data['entry']['y']), direction, direction * 4, words,
                      layout, passage, count, tile_indices(image, count, columns), blocks)


def scene_bundle(scene):
    """Write one structured scene as the versioned TTSC container."""
    width, height = validate_scene_extent(scene.width, scene.height, 'TTSC')
    layout = scene.layout
    passage = scene.passage
    tiles = scene.tiles
    palette = scene.palette
    cell_count = width * height * 16
    if len(layout) != width * height or len(passage) != width * height:
        raise ValueError('Scene grids disagree with their dimensions')
    if any(value > 2 for value in passage):
        raise ValueError('Invalid semantic passage value')
    if not 64 <= len(palette) <= 4096 or len(palette) % 16 or len(tiles) != scene.tile_count * 64:
        raise ValueError('Scene palette or tile bank has an invalid length')
    tile_count = scene.tile_count
    encoded_blocks = []
    for index in range(len(scene.blocks) // 16):
        record = bytearray()
        for tile, bank, flip_x, flip_y, foreground in scene.blocks[index * 16:(index + 1) * 16]:
            encoded_tile = 0xFFFF if tile is None else tile
            if not 0 <= bank < len(palette) // 16:
                raise ValueError('Scene palette bank out of range')
            if tile is not None and tile >= tile_count:
                raise ValueError('Tile reference out of range')
            flags = (1 if flip_x else 0) | (2 if flip_y else 0) | (4 if foreground else 0)
            record.extend(struct.pack('<HBB', encoded_tile, bank, flags))
        encoded_blocks.append([record[row * 16:(row + 1) * 16] for row in range(4)])
    if any(block >= len(encoded_blocks) for block in layout):
        raise ValueError('Block reference out of range')
    cells = bytearray()
    for tile_y in range(height * 4):
        block_y, row = divmod(tile_y, 4)
        for block_x in range(width):
            cells.extend(encoded_blocks[layout[block_y * width + block_x]][row])
    colors = b''.join(struct.pack('<I', word) for word in palette)
    header = struct.pack('<4sHHHHhhHHBBHHHII', b'TTSC', 2, 36, width, height,
                         scene.camera[0], scene.camera[1],
                         scene.entry[0], scene.entry[1], scene.facing, scene.pose, tile_count, len(palette), 0,
                         cell_count, len(passage))
    return header + colors + bytes(passage) + bytes(cells) + bytes(tiles)


def finalize_scene_assets(files):
    """Publish versioned scene containers and drop the structured records."""
    prefixes = sorted({name.rsplit('/', 1)[0] + '/' for name in files
                       if name.startswith('assets/scenes/') and name.endswith('/scene')})
    for prefix in prefixes:
        files[prefix + 'scene.ttsc'] = scene_bundle(files[prefix + 'scene'])
        del files[prefix + 'scene']


def compile_actor(path):
    image = open_indices(path, (128, 128))
    pixels = image.tobytes()
    rows = [pixels[y * 128:(y + 1) * 128] for y in range(128)]
    data = bytearray()
    for frame in range(16):
        fx, fy = frame % 4 * 32, frame // 4 * 32
        for tile in range(16):
            tx, ty = fx + tile // 4 * 8, fy + tile % 4 * 8
            for y in range(8):
                data.extend(rows[ty + y][tx:tx + 8])
    return atlas_from_indices(data, 256, 16)


def compiled_file_units(source):
    """Yield independently cacheable scene, overworld and actor compilation units."""
    scenes_dir = source / 'scenes'
    overworld = _load_overworld_locations(scenes_dir)
    overworld_base = overworld[1] if overworld else None
    for scene in sorted(scenes_dir.iterdir()):
        if not scene.is_dir() or scene.name in (overworld_base, 'tilesets'):
            continue
        tileset = scene_tileset(read_json(scene / 'scene.json'))
        yield (f'scene/{scene.name}', (f'scenes/{scene.name}', f'scenes/tilesets/{tileset}.png'),
               lambda scene=scene: ((f'scenes/{scene.name}/scene', compile_scene(scene)),))
    if overworld:
        map_id, _, base_dir, locations, triggers, table_path = overworld
        tileset = scene_tileset(read_json(base_dir / 'scene.json'))
        def read_overworld():
            base_data = _apply_location_tiles(read_json(base_dir / 'scene.json'), locations, triggers, table_path)
            compiled_base = compile_scene(base_dir, base_data)
            return [(f'scenes/{map_id:04X}_{loc["visual"]:04X}/scene',
                     compiled_base.derived(loc['entry'], loc['camera_cells'])) for loc in locations]
        yield (f'overworld/{map_id:04X}',
               (f'scenes/{base_dir.name}', f'scenes/tilesets/{tileset}.png',
                'scenes/overworld_locations.json', 'scenes/maps.json'),
               read_overworld)
    for path in sorted((source / 'actors').glob('*.png')):
        yield (f'actor/{path.stem}', (f'actors/{path.name}',),
               lambda path=path: ((f'source/world/sheets/{path.stem}.atlas', compile_actor(path)),))


def compiled_files(source):
    for _, _, read in compiled_file_units(source):
        yield from read()
