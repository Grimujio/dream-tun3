"""Normalize source artwork into one RGBA sprite format before runtime publication."""
import copy
import json
import re
import struct


UNBOUND = 65535
WORLD_MOTION_SOURCE = 'actors/world_motion.json'
WORLD_MOTION_DIRECTIONS = ('north', 'south', 'west', 'east')


def world_motion_frames(profile):
    return sorted({profile['jump'], *(
        frame for sequence in profile['walk'].values() for frame in sequence
    )}, key=int)


def read_world_motion(source):
    document = json.loads((source / WORLD_MOTION_SOURCE).read_text(encoding='utf-8'))
    if (not isinstance(document, dict) or set(document) != {'schema', 'default', 'characters'}
            or type(document['schema']) is not int or document['schema'] != 1
            or not isinstance(document['characters'], dict)):
        raise ValueError(f'{WORLD_MOTION_SOURCE}: invalid motion schema')

    def frame_key(key):
        return isinstance(key, str) and re.fullmatch(r'0|[1-9][0-9]*', key) is not None

    for name, profile in [('default', document['default']), *document['characters'].items()]:
        if (not isinstance(profile, dict) or set(profile) != {'walk', 'jump'}
                or not isinstance(profile['walk'], dict) or set(profile['walk']) != set(WORLD_MOTION_DIRECTIONS)
                or not frame_key(profile['jump'])):
            raise ValueError(f'{WORLD_MOTION_SOURCE}/{name}: invalid motion profile')
        for direction, sequence in profile['walk'].items():
            if (not isinstance(sequence, list) or not sequence
                    or not all(frame_key(frame) for frame in sequence)):
                raise ValueError(f'{WORLD_MOTION_SOURCE}/{name}/{direction}: invalid walk frame sequence')
    default = document['default']
    if (any(int(frame) >= 16 for sequence in default['walk'].values() for frame in sequence)
            or int(default['jump']) > 16):
        raise ValueError(f'{WORLD_MOTION_SOURCE}/default: frame exceeds the NPC sheet')
    return document


def validate_clip_stops(value):
    if isinstance(value, dict):
        if 'terminal' in value or ('clear_on_stop' in value and type(value['clear_on_stop']) is not bool):
            raise ValueError('Battle clips use a boolean clear_on_stop')
        for child in value.values():
            validate_clip_stops(child)
    elif isinstance(value, list):
        for child in value:
            validate_clip_stops(child)


def tile_pixel(data, tile, x, y):
    return data[tile * 64 + y * 8 + x]


def atlas_indices(data, count):
    """Return the byte-per-pixel tile bank from one versioned TTAT container."""
    if len(data) != 16 + count * 64:
        raise ValueError('Indexed tile container length does not match its tile count')
    magic, version, format, stored_count, _columns, _reserved = struct.unpack_from('<4sHHIHH', data)
    if (magic, version, format, stored_count) != (b'TTAT', 1, 16, count):
        raise ValueError('Invalid indexed tile container')
    return data[16:]


class Sprites:
    def __init__(self, prefix):
        self.prefix = prefix
        self.pixels, self.roles = bytearray(), bytearray()
        self.frames = {}

    def image(self, width, height, sample, **geometry):
        offset = len(self.pixels) // 4
        for y in range(height):
            for x in range(width):
                rgba, role = sample(x, y)
                if len(rgba) != 4:
                    raise ValueError('An RGBA pixel is [red, green, blue, alpha]')
                self.pixels.extend(rgba)
                self.roles.extend(struct.pack('>H', role))
        result = dict(width=width, height=height, offset=offset, x=0, y=0, priority=False)
        result.update(geometry)
        return result

    def finish(self, extra=None, omit_bindings=False):
        definition = dict(schema=1, format='rgba8', pixels=self.prefix + '.rgba')
        if not omit_bindings:
            definition['bindings'] = self.prefix + '.roles'
        definition['frames'] = self.frames
        definition.update(extra or {})
        files = {self.prefix + '.json': encode(definition), self.prefix + '.rgba': bytes(self.pixels)}
        if not omit_bindings:
            files[self.prefix + '.roles'] = bytes(self.roles)
        return files


def encode(value):
    return (json.dumps(value, ensure_ascii=False, indent=2) + '\n').encode('utf-8')


def backdrop_colour(image):
    """The flat colour that surrounds an opaque drawing."""
    width, height = image.size
    strips = [image.crop((0, 0, width, 1)), image.crop((0, height - 1, width, height)),
              image.crop((0, 0, 1, height)), image.crop((width - 1, 0, width, height))]
    counts = {}
    for strip in strips:
        for count, colour in strip.getcolors(maxcolors=1 << 20):
            counts[colour] = counts.get(colour, 0) + count
    return max(counts, key=counts.get)


def premultiply(image):
    """Move a drawing's colour into the premultiplied space the resampler needs."""
    from PIL import Image, ImageChops
    red, green, blue, alpha = image.split()
    return Image.merge('RGBA', (ImageChops.multiply(red, alpha), ImageChops.multiply(green, alpha),
                                 ImageChops.multiply(blue, alpha), alpha))


def matted_premultiplied(image, backdrop):
    """Split an opaque drawing into its premultiplied sprite colour and alpha.

    The drawing shows the sprite painted on the backdrop, so the distance from
    the backdrop measures how much of the sprite covers each pixel.
    """
    from PIL import Image, ImageChops
    solid = Image.new('RGB', image.size, backdrop)
    difference = ImageChops.difference(image.convert('RGB'), solid)
    red, green, blue = difference.split()
    alpha = ImageChops.lighter(ImageChops.lighter(red, green), blue)
    inverse = ImageChops.invert(alpha)
    channels = [ImageChops.subtract(channel, ImageChops.multiply(inverse, background))
                for channel, background in zip(image.convert('RGB').split(), solid.split())]
    return Image.merge('RGBA', (*channels, alpha))


def resize_premultiplied(premultiplied, size):
    """Resample a premultiplied drawing into the frame box."""
    from PIL import Image
    if premultiplied.size == size:
        return premultiplied
    shrinking = premultiplied.size[0] > size[0] and premultiplied.size[1] > size[1]
    filter = Image.Resampling.BOX if shrinking else Image.Resampling.NEAREST
    return premultiplied.resize(size, filter)


def resolve_alpha(premultiplied, backdrop):
    """Return the straight colour drawing and keep the sprite's interior whole."""
    from PIL import Image
    pixels = []
    data = premultiplied.tobytes()
    for offset in range(0, len(data), 4):
        red, green, blue, alpha = data[offset:offset + 4]
        if alpha == 0:
            pixels.append((0, 0, 0, 0))
        elif alpha == 255:
            pixels.append((red, green, blue, 255))
        else:
            pixels.append((min(255, red * 255 // alpha), min(255, green * 255 // alpha),
                           min(255, blue * 255 // alpha), alpha))
    result = Image.new('RGBA', premultiplied.size)
    result.putdata(pixels)
    return restore_interior(result, backdrop) if backdrop else result


def restore_interior(image, backdrop):
    """Keep the parts of the sprite that share the backdrop colour opaque."""
    from PIL import Image, ImageDraw
    candidate = image.getchannel('A').point(lambda value: 0 if value == 0 else 255)
    pixels = candidate.load()
    width, height = candidate.size
    seed = None
    for x, y in ((0, 0), (width - 1, 0), (0, height - 1), (width - 1, height - 1)):
        if pixels[x, y] == 0:
            seed = (x, y)
            break
    if seed is None:
        return image
    ImageDraw.floodfill(candidate, seed, 128, thresh=0)
    holes = candidate.point(lambda value: 255 if value == 0 else 0)
    if not holes.getbbox():
        return image
    filled = Image.new('RGBA', image.size, tuple(backdrop) + (255,))
    return Image.composite(filled, image, holes)


def source_frame(path, size):
    """Read one authored drawing and normalise it into the frame box.

    Source drawings may be painted at any resolution and with or without an
    alpha channel.  A drawing without alpha is read as a sprite standing on
    the flat backdrop that surrounds it: the backdrop becomes transparent and
    the remaining art is resampled into the frame box the manifest declares.
    """
    from PIL import Image
    with Image.open(path) as loaded:
        if loaded.format != 'PNG' or loaded.mode == 'P':
            raise ValueError(f'{path}: character art must be a true colour PNG')
        image = loaded.convert('RGBA')
        matted = loaded.mode not in ('RGBA', 'LA') and 'transparency' not in loaded.info
    if not matted:
        if image.size == size:
            return image
        premultiplied = premultiply(image)
        backdrop = None
    else:
        backdrop = backdrop_colour(image.convert('RGB'))
        premultiplied = matted_premultiplied(image, backdrop)
    return resolve_alpha(resize_premultiplied(premultiplied, size), backdrop)


def frame_pixels(image):
    """Sample one normalised frame without a per-pixel call into the decoder."""
    data = image.tobytes()
    stride = image.size[0] * 4
    return lambda x, y: (data[(y * stride) + x * 4:(y * stride) + x * 4 + 4], UNBOUND)


def authored(selected, root, motion):
    """Compile one PNG art directory into a pure colour sprite bank.

    The art carries its own colours, so the bank needs no palette bindings.
    Every drawing is normalised into the frame box its manifest declares.
    """
    manifest = json.loads((selected / 'battle/manifest.json').read_text(encoding='utf-8'))
    if not isinstance(manifest, dict) or manifest.get('schema') != 1:
        raise ValueError('Invalid character art manifest')

    def visible_non_black(path, image):
        pixels = image.tobytes()
        for offset in range(0, len(pixels), 4):
            if pixels[offset + 3] and any(pixels[offset:offset + 3]):
                return
        raise ValueError(f'{path}: hit frame has no visible non-black colour')

    validate_clip_stops(manifest['clips'])
    hit = dict(manifest['hit'])
    if 'palette' in hit:
        raise ValueError(f'{selected}/battle/manifest.json: hit/palette: character hit art must be true colour')
    hit_frames = {str(frame) for frame, _ticks in hit['animation']['frames']}
    products = {}
    world = Sprites(root + '/world')
    for pose in world_motion_frames(motion):
        pose_path = selected / f'world/frames/pose-{int(pose):02}.png'
        if not pose_path.is_file():
            raise ValueError(f'{pose_path}: missing declared world motion frame {pose}')
        from PIL import Image
        with Image.open(pose_path) as probe:
            pw, ph = probe.size
        target = (pw, ph) if pw == 32 and 32 <= ph <= 48 else (32, 32)
        image = source_frame(pose_path, target)
        world.frames[pose] = {'parts': [world.image(target[0], target[1], frame_pixels(image), **{'y': 24 - target[1]})]}
    products.update(world.finish(omit_bindings=True))
    battle = Sprites(root + '/battle')
    for identity, frame in manifest['frames'].items():
        parts = []
        for part in frame['parts']:
            path = selected / part['file']
            if not path.resolve().is_relative_to(selected.resolve()):raise ValueError('Battle image escapes source')
            image = source_frame(path, (part['width'], part['height']))
            if str(identity) in hit_frames:visible_non_black(path, image)
            parts.append(battle.image(part['width'], part['height'],
                                      frame_pixels(image),
                                      x=part['x'], y=part['y'], priority=part['priority']))
        entry = {'parts': parts}
        if frame.get('name'):entry['name'] = frame['name']
        battle.frames[str(identity)] = entry
    products.update(battle.finish(dict(clips=manifest['clips'], hit=hit, effect_frames=manifest['effect_frames']),
                                  omit_bindings=True))
    ui=Sprites(root+'/ui')
    for name in ('menu','record','shop_first','shop_second'):
        path=selected/f'ui/{name}.png'
        if not path.resolve().is_relative_to(selected.resolve()):raise ValueError('UI image escapes source')
        expected=40 if name=='menu' else 32
        image=source_frame(path,(expected,expected))
        ui.frames[name]={'parts':[ui.image(expected,expected,frame_pixels(image))]}
    products.update(ui.finish(omit_bindings=True))
    return products


def npc_world(data, prefix, jump=None):
    data = atlas_indices(data, 256)
    jump = atlas_indices(jump, 16) if jump is not None else None
    sprites = Sprites(prefix)
    for pose in range(17 if jump is not None else 16):
        def sample(x, y):
            value = tile_pixel(jump if pose == 16 else data,
                               (0 if pose == 16 else pose * 16) + x // 8 * 4 + y // 8, x % 8, y % 8)
            return (0, 0, 0, 255 if value else 0), value
        sprites.frames[str(pose)] = {'parts': [sprites.image(32, 32, sample)]}
    return sprites.finish()


def compile_npc_layouts(source):
    document = json.loads((source / 'world_layouts.json').read_text(encoding='utf-8'))
    if set(document) != {'schema', 'default', 'profiles'} or document['schema'] != 2:
        raise ValueError('Invalid NPC layout schema')
    profiles = document['profiles']
    if not isinstance(profiles, dict) or not profiles or document['default'] not in profiles:
        raise ValueError('Missing default NPC layout profile')
    fields = {'x', 'y', 'flip_x', 'flip_y', 'priority', 'palette'}
    for name, poses in profiles.items():
        if not isinstance(name, str) or not name or not isinstance(poses, list) or len(poses) != 17:
            raise ValueError('Invalid NPC layout profile')
        for pose in poses:
            if not isinstance(pose, dict) or set(pose) != fields:
                raise ValueError('Invalid NPC pose layout')
            if any(type(pose[key]) is not int or not -32768 <= pose[key] <= 32767 for key in ('x', 'y')):
                raise ValueError('NPC pose offset outside range')
            if any(type(pose[key]) is not bool for key in ('flip_x', 'flip_y', 'priority')):
                raise ValueError('Invalid NPC pose flags')
            if type(pose['palette']) is not int or not 0 <= pose['palette'] <= 3:
                raise ValueError('Invalid NPC pose palette')
    return encode(document)


def normalize_npcs(files):
    result = {}
    for name, data in files.items():
        if name.startswith('source/world/sheets/') and name.endswith('.atlas'):
            identity = name.rsplit('/', 1)[1].removesuffix('.atlas')
            prefix = f'npcs/{identity}/world'
            if prefix + '.json' in files:
                raise ValueError(f'NPC {identity} has both a legacy actor sheet and authored art')
            result.update(npc_world(data, prefix, files.get(f'source/world/jumps/actor_{identity}.atlas')))
    return result


def replace_world_sheet(files, prefix, data, layouts=None):
    """Replace ordinary poses in an RGBA bank while preserving its jump pose."""
    descriptor = json.loads(files[prefix + '.json'])
    sprites = Sprites(prefix)
    for pose in range(16):
        layout = layouts[pose] if layouts is not None else dict(x=0,y=0,flip_x=False,flip_y=False,priority=False,palette=0)
        def sample(x,y):
            sx,sy=(31-x if layout['flip_x'] else x),(31-y if layout['flip_y'] else y)
            value=tile_pixel(data,pose*16+sx//8*4+sy//8,sx%8,sy%8)
            return (0,0,0,255 if value else 0),layout['palette']*16+value
        sprites.frames[str(pose)]={'parts':[sprites.image(32,32,sample,x=layout['x'],y=layout['y'],priority=layout['priority'])]}
    base=len(sprites.pixels)//4
    if '16' in descriptor['frames']:
        sprites.pixels.extend(files[descriptor['pixels']]);sprites.roles.extend(files[descriptor['bindings']])
        frame=copy.deepcopy(descriptor['frames']['16'])
        for part in frame['parts']:part['offset']+=base
        sprites.frames['16']=frame
    return sprites.finish()
