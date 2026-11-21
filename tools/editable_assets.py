"""Compile editable scene and indexed-image sources into resource bytes."""
import json
import struct
from pathlib import Path
from asset_attributes import encode_cell

ROOT = Path(__file__).resolve().parents[1]
# OriginalWorld's unchanged native field-attribute workspace.
WORLD_ATTRIBUTE_CELLS = 4096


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



def byte_grid(grid, width, height):
    if len(grid) != height or any(len(row) != width for row in grid):
        raise ValueError('Scene grid dimensions disagree with width/height')
    return bytes(value for row in grid for value in row)


def scene_dimensions(data, source):
    width, height = data['width'], data['height']
    if data['schema'] != 2:
        raise ValueError(f'{source}/scene.json/schema: unsupported scene schema')
    for name,value in (('width',width),('height',height)):
        if type(value) is not int or not 1<=value<=255:
            raise ValueError(f'{source}/scene.json/{name}: expected integer in 1..255')
    if width*height>WORLD_ATTRIBUTE_CELLS:
        raise ValueError(f'{source}/scene.json/dimensions: exceeds native {WORLD_ATTRIBUTE_CELLS}-cell workspace')
    return width, height


def scene_trigger_inputs(data, source):
    width, height = scene_dimensions(data, source)
    return bytes((width, height)), byte_grid(data['attributes'], width, height)


def compile_scene(source):
    data = read_json(source / 'scene.json')
    dimensions, attributes = scene_trigger_inputs(data, source)
    width, height = dimensions
    metadata=bytearray(16)
    reserved=data['metadata_reserved_fields']
    if set(reserved)!={str(i) for i in (2,3,12,13,14,15)}:raise ValueError('Scene reserved metadata offsets changed')
    for key,value in reserved.items():metadata[int(key)]=value
    metadata[4:6]=bytes((data['camera_cells']['x'],data['camera_cells']['y']))
    metadata[10:12]=bytes((data['entry']['direction'],data['entry']['pose']))
    if len(metadata) != 16:
        raise ValueError('Scene metadata length changed')
    metadata[0:2] = dimensions
    metadata[6:10] = struct.pack('>HH', data['entry']['x'], data['entry']['y'])
    count, columns = data['tile_count'], data['tile_sheet_columns']
    image = open_indices(source / data['tile_sheet'], (columns * 8, ((count + columns - 1) // columns) * 8))
    blocks = bytearray()
    for block in data['blocks']:
        if len(block) != 16:
            raise ValueError('Each 32x32 block must contain sixteen tiles')
        for part in block:
            tile, palette = part['tile'], part['palette_bank']
            # Unused block definitions may refer outside this scene's tile
            # bank. Preserve them, but validate every block used by the map.
            if not 0 <= tile + 512 <= 2047 or not 0 <= palette < 4:
                raise ValueError('Block tile/palette reference out of range')
            value = tile + 512 | palette << 13
            value |= 0x800 if part['flip_x'] else 0
            value |= 0x1000 if part['flip_y'] else 0
            value |= 0x8000 if part['foreground'] else 0
            blocks.extend(struct.pack('>H', value))
    if len(data['palette_words']) != 64:
        raise ValueError('Scene needs four 16-color palette banks')
    layout = byte_grid(data['layout'], width, height)
    if any(block >= len(data['blocks']) for block in layout):
        raise ValueError('Layout block reference out of range')
    for block in set(layout):
        if any(not 0 <= part['tile'] < count for part in data['blocks'][block]):
            raise ValueError('A used block refers outside the scene tile bank')
    return {'metadata.bin': bytes(metadata), 'palette.bin': struct.pack('>64H', *data['palette_words']),
            'layout.bin': layout, 'attributes.bin': attributes,
            'tiles.bin': pack_tiles(image, count, columns), 'blocks.bin': bytes(blocks)}


def compiled_files(source):
    for scene in sorted((source / 'scenes').iterdir()):
        for name, data in compile_scene(scene).items():
            yield f'scenes/{scene.name}/{name}', data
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
