"""Compile indexed sprite sheets using the authored colour and foreground ranges."""
from PIL import Image

from character_runtime import UNBOUND
from resource_pipeline import read_json, safe

def color_bindings(document):
    transparent = document['transparent']
    if type(transparent) is not int or not 0 <= transparent <= 255:
        raise ValueError('Invalid transparent sprite index')
    bindings = {transparent: (UNBOUND, False)}
    for row in document['rows']:
        start, bank, first, count = (row[key] for key in ('start', 'bank', 'first', 'count'))
        foreground = row['foreground']
        if (not all(type(n) is int for n in (start, bank, first, count)) or
                not 0 <= bank <= 255 or not 0 <= start < start + count <= 256 or
                not 0 <= first < first + count <= 16 or type(foreground) is not bool):
            raise ValueError('Invalid sprite colour binding range')
        for offset in range(count):
            if start + offset in bindings:
                raise ValueError('Overlapping sprite colour bindings')
            role = (256 + bank * 16 if bank else 0) + first + offset
            bindings[start + offset] = role, foreground
    return transparent, bindings


class Sheet:
    """One baked image: indexed cells, or an authored RGBA picture."""

    def __init__(self, path, bindings):
        with Image.open(path) as loaded:
            if loaded.format != 'PNG':
                raise ValueError(f'{path}: expected a PNG image')
            self.path, self.mode = path, loaded.mode
            self.width, self.height = loaded.size
            if loaded.mode == 'P':
                if 'transparency' in loaded.info:
                    raise ValueError(f'{path}: index 0 is the transparent color; drop the PNG transparency chunk')
                self.indices = loaded.tobytes()
                if not set(self.indices).issubset(bindings):
                    raise ValueError(f'{path}: unmapped sprite colour')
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

    def __init__(self, source):
        self.transparent, self.bindings = color_bindings(read_json(source / 'graphics' / 'sprite_colors.json'))
        self.sheets = {}
        self.parts = {}

    def sheet(self, folder, filename, location):
        if not isinstance(filename, str) or not filename:
            raise ValueError(f'{location}: missing image file')
        path = safe(folder, filename)
        if path not in self.sheets:
            self.sheets[path] = Sheet(path, self.bindings)
        return self.sheets[path]

    def indexed(self, folder, filename, location):
        sheet = self.sheet(folder, filename, location)
        if sheet.mode != 'P':
            raise ValueError(f'{location}: expected an indexed image, got {sheet.mode}')
        return sheet

    def frame(self, sprites, folder, entry, location, flip_x=False):
        """A sprite frame placed at the entry anchor; optionally the whole image mirrored."""
        sheet = self.indexed(folder, entry.get('file'), location)
        if any(self.bindings[index][1] for index in set(sheet.indices)):
            raise ValueError(f'{location}: a sprite frame keeps priority in its manifest, not in its pixels')
        priority = entry.get('priority', False)
        if type(priority) is not bool:
            raise ValueError(f'{location}: the frame priority must be a boolean')
        width = sheet.width
        key = (sheet.path, priority, flip_x)
        part = self.parts.get(key)
        if part is None:
            def sample(x, y, sheet=sheet, width=width):
                index = sheet.indices[y * width + (width - 1 - x if flip_x else x)]
                if index == self.transparent:
                    return (0, 0, 0, 0), UNBOUND
                return sheet.rgba[index], self.bindings[index][0]

            part = sprites.image(width, sheet.height, sample, priority=priority)
            self.parts[key] = part
        x, y = entry.get('x', 0), entry.get('y', 0)
        if type(x) is not int or type(y) is not int:
            raise ValueError(f'{location}: the image anchor must be an [x, y] pair')
        return [dict(part, x=part['x'] + x, y=part['y'] + y)]

    def layer(self, sprites, folder, entry, location, x=0, y=0, crop=True):
        """A full-screen image as parts: its size, and cells over sprites come first.

        Cropped parts keep only the used rectangle of each kind. Uncropped parts span the whole
        image, for images the caller addresses by pixel inside the image.
        """
        sheet = self.indexed(folder, entry.get('file'), location)
        if type(x) is not int or type(y) is not int:
            raise ValueError(f'{location}: the image anchor must be an [x, y] pair')
        boxes = {}
        for position, index in enumerate(sheet.indices):
            if index != self.transparent:
                px, py = position % sheet.width, position // sheet.width
                box = boxes.setdefault(self.bindings[index][1], [px, py, px + 1, py + 1])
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
                if index == self.transparent or self.bindings[index][1] != over:
                    return (0, 0, 0, 0), UNBOUND
                return sheet.rgba[index], self.bindings[index][0]

            parts.append(sprites.image(right - left, bottom - top, sample, x=x + left, y=y + top, priority=over))
        return {'size': [sheet.width, sheet.height], 'parts': parts}


class Probe:
    """Accepts part records without storing pixels (validation only)."""

    def image(self, width, height, sample, **geometry):
        part = dict(width=width, height=height, offset=0, x=0, y=0, priority=False)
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
