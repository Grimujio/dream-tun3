"""Baked indexed images and their compilation into RGBA sprite parts.

A baked image is an indexed PNG that keeps a palette place per pixel. Index 0 is transparent; the
low six bits of a nonzero index hold 1 + bank * 15 + (color - 1): color `color` of palette row
`bank` of a live 64-color palette, so the image follows palette changes exactly like the original
tiles did. The PNG palette only previews the colors. In a full-screen image bit 64 marks a cell
that draws over sprites (the tile's foreground flag).

A sprite frame entry is `{file, x, y, pieces}`: `x`, `y` place the image against the sprite origin
and `pieces` are `[x, y, width, height, priority]` rectangles inside the image. The runtime
publishes one sprite part per piece, so a publication budget and a wrap window apply per piece and
an earlier piece wins where pieces overlap.
"""
from PIL import Image

from character_runtime import UNBOUND
from resource_pipeline import read_json, safe

COLORS = 15
BANKS = 4
# Index bit of a full-screen cell that draws over sprites (the tile's foreground flag).
OVER = 64
MAX_INDEX = OVER + BANKS * COLORS


def role(index):
    """The live palette place of a nonzero color index."""
    place = (index & ~OVER) - 1
    color, bank = place % COLORS + 1, place // COLORS
    return color if bank == 0 else 256 + bank * 16 + color


class Sheet:
    """One baked image: indexed cells, or an authored RGBA picture."""

    def __init__(self, path):
        with Image.open(path) as loaded:
            if loaded.format != 'PNG':
                raise ValueError(f'{path}: expected a PNG image')
            self.path, self.mode = path, loaded.mode
            self.width, self.height = loaded.size
            if loaded.mode == 'P':
                if 'transparency' in loaded.info:
                    raise ValueError(f'{path}: index 0 is the transparent color; drop the PNG transparency chunk')
                self.indices = loaded.tobytes()
                if any(index > MAX_INDEX for index in set(self.indices)):
                    raise ValueError(f'{path}: color index outside the four palette rows')
                palette = (loaded.getpalette() or [])[:256 * 3]
                palette += [0, 0, 0] * (256 - len(palette) // 3)
                self.rgba = [tuple(palette[index * 3:index * 3 + 3]) + (255,) for index in range(256)]
            elif loaded.mode == 'RGBA':
                self.pixels = loaded.copy().load()
            else:
                raise ValueError(f'{path}: expected an indexed or RGBA PNG')

    def preview(self):
        """The image as the build shows it with its preview colors (authoring tools only)."""
        with Image.open(self.path) as loaded:
            if loaded.mode != 'P':
                return loaded.convert('RGBA')
            return Image.frombytes('P', (self.width, self.height), self.indices).convert('RGBA')


class Images:
    """Loads each image once and turns manifest entries into sprite parts."""

    def __init__(self):
        self.sheets = {}
        self.parts = {}

    def sheet(self, folder, filename, location):
        if not isinstance(filename, str) or not filename:
            raise ValueError(f'{location}: missing image file')
        path = safe(folder, filename)
        if path not in self.sheets:
            self.sheets[path] = Sheet(path)
        return self.sheets[path]

    def indexed(self, folder, filename, location):
        sheet = self.sheet(folder, filename, location)
        if sheet.mode != 'P':
            raise ValueError(f'{location}: expected an indexed image, got {sheet.mode}')
        return sheet

    def pieces(self, sprites, folder, entry, location, wrap):
        """One sprite part per piece; a wrapped piece costs one publication slot and wraps by itself."""
        try:
            pieces = entry.get('pieces')
            if not isinstance(pieces, list) or not 0 < len(pieces) <= 80:
                raise ValueError('expected 1..80 pieces')
            sheet = self.indexed(folder, entry.get('file'), location)
            geometry = tuple(tuple(piece[:5]) for piece in pieces)
            key = (sheet.path, geometry, wrap)
            if key in self.parts:
                return self.parts[key]
            if any(index & OVER for index in set(sheet.indices)):
                raise ValueError('a sprite frame keeps priority per piece, not in its pixels')
            for px, py, width, height, priority in geometry:
                if any(type(value) is not int for value in (px, py, width, height)) or not isinstance(priority, bool):
                    raise ValueError('a piece is [x, y, width, height, priority]')
                if min(px, py) < 0 or min(width, height) < 8 or width % 8 or height % 8:
                    raise ValueError('a piece is a whole number of 8 pixel cells inside its image')
                if px + width > sheet.width or py + height > sheet.height:
                    raise ValueError('a piece lies outside its image')
            parts = []
            for px, py, width, height, priority in geometry:
                base = py * sheet.width + px

                def sample(x, y, sheet=sheet, base=base):
                    index = sheet.indices[base + y * sheet.width + x]
                    if not index:
                        return (0, 0, 0, 0), UNBOUND
                    return sheet.rgba[index], role(index)

                parts.append(sprites.image(width, height, sample, x=px, y=py, priority=priority, cost=1, wrap=wrap))
            self.parts[key] = parts
            return parts
        except (KeyError, TypeError, ValueError) as error:
            raise ValueError(f'{location}: {error}') from None

    def frame(self, sprites, folder, entry, location, wrap=True, flip_x=False):
        """A sprite frame placed at the entry anchor; optionally the whole image mirrored."""
        if 'pieces' not in entry:
            # A whole image is one part; its pixels never carry the over-sprite flag.
            sheet = self.indexed(folder, entry.get('file'), location)
            width = sheet.width
            if any(index & OVER for index in set(sheet.indices)):
                raise ValueError('a sprite frame keeps priority per piece, not in its pixels')

            def sample(x, y, sheet=sheet, width=width):
                index = sheet.indices[y * width + (width - 1 - x if flip_x else x)]
                if not index:
                    return (0, 0, 0, 0), UNBOUND
                return sheet.rgba[index], role(index)

            parts = [sprites.image(width, sheet.height, sample, cost=1, wrap=wrap)]
        else:
            if flip_x:
                # A mirrored piece is the same rectangle read from the other side of the image.
                sheet = self.indexed(folder, entry['file'], location)
                entry = dict(entry, pieces=[[sheet.width - px - width, py, width, height, priority]
                                            for px, py, width, height, priority in entry['pieces']])
            parts = self.pieces(sprites, folder, entry, location, wrap)
        x, y = entry.get('x', 0), entry.get('y', 0)
        if type(x) is not int or type(y) is not int:
            raise ValueError(f'{location}: the image anchor must be an [x, y] pair')
        return [dict(part, x=part['x'] + x, y=part['y'] + y) for part in parts]

    def layer(self, sprites, folder, entry, location, x=0, y=0, crop=True):
        """A full-screen image as parts: its size, and cells over sprites come first.

        Cropped parts keep only the used rectangle of each kind. Uncropped parts span the whole
        image, for images the caller addresses by pixel inside the image.
        """
        sheet = self.indexed(folder, entry.get('file'), location)
        if entry.get('pieces'):
            raise ValueError(f'{location}: a full-screen image has no pieces')
        if type(x) is not int or type(y) is not int:
            raise ValueError(f'{location}: the image anchor must be an [x, y] pair')
        boxes = {}
        for position, index in enumerate(sheet.indices):
            if index:
                px, py = position % sheet.width, position // sheet.width
                box = boxes.setdefault(bool(index & OVER), [px, py, px + 1, py + 1])
                box[0], box[1] = min(box[0], px), min(box[1], py)
                box[2], box[3] = max(box[2], px + 1), max(box[3], py + 1)
                if not crop:
                    box[2], box[3] = sheet.width, sheet.height
        parts = []
        for over in (True, False):
            if over not in boxes:
                continue
            left, top, right, bottom = boxes[over]
            if not crop:
                left = top = 0

            def sample(px, py, sheet=sheet, over=over, left=left, top=top):
                index = sheet.indices[(top + py) * sheet.width + left + px]
                if not index or bool(index & OVER) != over:
                    return (0, 0, 0, 0), UNBOUND
                return sheet.rgba[index], role(index)

            parts.append(sprites.image(right - left, bottom - top, sample, x=x + left, y=y + top, priority=over))
        return {'size': [sheet.width, sheet.height], 'parts': parts}


class Probe:
    """Accepts part records without storing pixels (validation only)."""

    def image(self, width, height, sample, **geometry):
        part = dict(width=width, height=height, offset=0, x=0, y=0, priority=False, cost=1, wrap=False)
        part.update(geometry)
        return part


def manifest(folder, name, key, schema):
    path = folder / 'manifest.json'
    if not path.is_file():
        raise ValueError(f'{path}: missing {name} manifest')
    document = read_json(path)
    if document.get('schema') != schema or not isinstance(document.get(key), dict):
        raise ValueError(f'{path}: expected {name} manifest schema {schema}')
    return document
