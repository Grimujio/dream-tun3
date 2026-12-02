"""Normalize source artwork into one RGBA sprite format before runtime publication."""
import copy
import json
import struct


UNBOUND = 1023


def rgb(word):
    def channel(v):
        return (v << 5) | (v << 2) | (v >> 1)
    return (channel((word >> 1) & 7), channel((word >> 5) & 7), channel((word >> 9) & 7))


def tile_pixel(data, tile, x, y):
    byte = data[tile * 32 + y * 4 + x // 2]
    return byte & 15 if x & 1 else byte >> 4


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
        result = dict(width=width, height=height, offset=offset, x=0, y=0,
                      priority=False, cost=1, wrap=False)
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


def authored(selected, root):
    """Compile one PNG art directory into a pure colour sprite bank.

    The art carries its own colours, so the bank needs no palette bindings.
    """
    from PIL import Image
    from palette import pack_words
    manifest = json.loads((selected / 'battle/manifest.json').read_text(encoding='utf-8'))
    if not isinstance(manifest, dict) or manifest.get('schema') != 1:
        raise ValueError('Invalid character art manifest')
    products = {}
    world = Sprites(root + '/world')
    for pose in range(17):
        image = Image.open(selected / f'world/frames/pose-{pose:02}.png').convert('RGBA')
        if image.size != (32, 32):raise ValueError('World image must be 32x32')
        world.frames[str(pose)] = {'parts': [world.image(32, 32, lambda x,y:(image.getpixel((x,y)),UNBOUND), **{'y': -8})]}
    products.update(world.finish(omit_bindings=True))
    battle = Sprites(root + '/battle')
    for identity, frame in manifest['frames'].items():
        parts = []
        for part in frame['parts']:
            path = selected / part['file']
            if not path.resolve().is_relative_to(selected.resolve()):raise ValueError('Battle image escapes source')
            image = Image.open(path).convert('RGBA')
            if image.size != (part['width'], part['height']):raise ValueError('Battle part size mismatch')
            parts.append(battle.image(part['width'], part['height'],
                                      lambda x,y:(image.getpixel((x,y)),UNBOUND),
                                      x=part['x'], y=part['y'], priority=part['priority'],
                                      cost=part['cost'], wrap=part['wrap']))
        entry = {'parts': parts}
        if frame.get('name'):entry['name'] = frame['name']
        battle.frames[str(identity)] = entry
    hit = dict(manifest['hit'])
    if 'palette' in hit:hit['palette'] = pack_words(hit['palette'], 'hit/palette')
    products.update(battle.finish(dict(clips=manifest['clips'], hit=hit, effect_frames=manifest['effect_frames']),
                                  omit_bindings=True))
    ui=Sprites(root+'/ui')
    for name in ('menu','record','shop_first','shop_second'):
        path=selected/f'ui/{name}.png'
        if not path.resolve().is_relative_to(selected.resolve()):raise ValueError('UI image escapes source')
        image=Image.open(path).convert('RGBA');expected=40 if name=='menu' else 32
        if image.size!=(expected,expected):raise ValueError('Invalid UI image size')
        ui.frames[name]={'parts':[ui.image(expected,expected,lambda x,y:(image.getpixel((x,y)),UNBOUND))]}
    products.update(ui.finish(omit_bindings=True))
    return products


def npc_world(data, prefix, jump=None):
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
        if name.startswith('source/world/sheets/'):
            identity = name.rsplit('/', 1)[1].removesuffix('.bin')
            result.update(npc_world(data, f'npcs/{identity}/world', files.get(f'source/world/jumps/actor_{identity}.bin')))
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
