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


def compose_flare(descriptor, pixels, roles, source_art, files):
    """Fill the original character flare frames with the shared skill artwork."""
    effect = next(effect for effect in source_art['skill_effects'].values()
                  if effect['family'] == 'hero_flare')
    tiles = files[source_art['banks'][effect['tiles']]['file']]
    effect_tile_start = 0x41B
    effect_palette_role = 256 + 3 * 16
    colors = [(0, 0, 0)] * 3 + [rgb(word) for word in effect['palette']]
    pixels, roles = bytearray(pixels), bytearray(roles)

    for frame_id, _ in descriptor['clips']['flare']['frames']:
        frame = descriptor['frames'][str(frame_id)]
        source_parts = source_art['frames'][str(frame['source_frame'])]['parts']
        for part, source in zip(frame['parts'], source_parts, strict=True):
            attribute = source['attribute']
            if ((attribute >> 13) & 3) != 3:
                continue
            if any(part[field] != source[field] for field in ('x', 'y', 'width', 'height')):
                raise ValueError(f'Flare part geometry mismatch in frame {frame_id}')
            width, height = part['width'], part['height']
            first_tile = (attribute & 0x7FF) - effect_tile_start
            if first_tile < 0 or (first_tile + width * height // 64) * 32 > len(tiles):
                raise ValueError(f'Flare part outside the effect bank in frame {frame_id}')
            for y in range(height):
                sy = height - 1 - y if attribute & 0x1000 else y
                for x in range(width):
                    sx = width - 1 - x if attribute & 0x800 else x
                    tile = first_tile + (sx // 8) * (height // 8) + sy // 8
                    color = tile_pixel(tiles, tile, sx % 8, sy % 8)
                    offset = part['offset'] + y * width + x
                    pixels[offset * 4:offset * 4 + 4] = bytes((*colors[color], 255 if color else 0))
                    struct.pack_into('>H', roles, offset * 2, effect_palette_role + color)
    return bytes(pixels), bytes(roles)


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
                self.pixels.extend(rgba)
                self.roles.extend(struct.pack('>H', role))
        result = dict(width=width, height=height, offset=offset, x=0, y=0,
                      priority=False, cost=1, wrap=False)
        result.update(geometry)
        return result

    def finish(self, extra=None):
        definition = dict(schema=1, format='rgba8', pixels=self.prefix + '.rgba',
                          bindings=self.prefix + '.roles', frames=self.frames)
        definition.update(extra or {})
        return {self.prefix + '.json': encode(definition), self.prefix + '.rgba': bytes(self.pixels),
                self.prefix + '.roles': bytes(self.roles)}


def encode(value):
    return (json.dumps(value, ensure_ascii=False, indent=2) + '\n').encode('utf-8')


def authored(selected, spec, shared):
    """Compile PNG authoring directly; RGBA input has no tile/color-count restriction."""
    from PIL import Image
    import hashlib
    root = spec['output']
    products = {}
    world = Sprites(root + '/world')
    for pose in range(17):
        image = Image.open(selected / f'world/frames/pose-{pose:02}.png').convert('RGBA')
        if image.size != (32, 32):raise ValueError('World image must be 32x32')
        world.frames[str(pose)] = {'parts': [world.image(32, 32, lambda x,y:(image.getpixel((x,y)),UNBOUND), **{'y': -8})]}
    products.update(world.finish())
    native = json.loads((selected / spec['native_frames']).read_text(encoding='utf-8'))
    actions = json.loads((selected / 'battle/manifest.json').read_text(encoding='utf-8'))
    battle = Sprites(root + '/battle');ids = {}
    words = spec['palette_words'];mapping = [0]
    for word in words[1:]:
        if word not in shared[1:]:shared.append(word)
        mapping.append(shared.index(word,1))
    for name, record in native['frames'].items():
        path=(selected / spec['native_frames']).parent / record['file']
        if not path.resolve().is_relative_to(selected.resolve()):raise ValueError('Battle image escapes source')
        if hashlib.sha256(path.read_bytes()).hexdigest()!=record['sha256']:raise ValueError('Battle frame checksum mismatch: '+name)
        image=Image.open(path);rgba=image.convert('RGBA')
        if image.size!=(96,64):raise ValueError('Battle frame must be 96x64')
        def sample(x,y):
            if image.mode=='P':
                index=image.getpixel((x,y))
                if index>=len(words):raise ValueError('Battle color outside declared palette')
                return (*rgb(words[index]),255 if index else 0),mapping[index]|0x4000
            return rgba.getpixel((x,y)),UNBOUND|0x4000
        identity=spec['frame_base']+len(ids);ids[name]=identity
        battle.frames[str(identity)]=dict(name=name,parts=[battle.image(96,64,sample,**{'x':-40,'y':-13,'cost':6})])
    hit_colors=[(255,255,255),(255,255,182),(255,219,73),(255,146,36),(182,36,0),
                (0,0,255),(73,182,255),(0,36,109),(0,73,182),(146,219,255),
                (255,219,146),(109,36,36),(0,0,0),(109,0,146),(182,182,182)]
    hit_words=[sum(round(c*7/255)<<(1+4*i) for i,c in enumerate(color)) for color in hit_colors]
    for number in range(1,4):
        name=f'impact-{number:02}';image=Image.open(selected/spec['impact_root']/(name+'.png')).convert('RGBA')
        if image.size!=(80,80):raise ValueError('Impact image must be 80x80')
        def sample(x,y):
            sx,sy=x-16,y+7
            if not 0<=sx<80 or not 0<=sy<80:return (0,0,0,0),UNBOUND|0x4000
            color=image.getpixel((sx,sy))
            if color[3]<128:return (0,0,0,0),UNBOUND|0x4000
            index=min(range(15),key=lambda n:sum((hit_colors[n][c]-color[c])**2 for c in range(3)))
            return (*rgb(hit_words[index]),255),UNBOUND|0x4000
        identity=spec['frame_base']+len(ids);ids[name]=identity
        battle.frames[str(identity)]=dict(name=name,parts=[battle.image(96,64,sample,**{'x':-40,'y':-13,'cost':6})])
    clips={}
    for name,action in actions['actions'].items():
        if name in spec['exclude_actions']:continue
        poses,ticks=action['frames'],action['ticks_60hz']
        if name in ('ko','standing'):poses,ticks=['ko'],[255 if name=='ko' else 1]
        if not poses or len(poses)!=len(ticks) or any(type(t)is not int or not 1<=t<=255 for t in ticks):raise ValueError('Invalid character clip timing')
        clips[name]=dict(frames=[[ids[p],t] for p,t in zip(poses,ticks)],signals=[3,5] if name=='attack' else [],
                         loop=name in ('idle','retreat','cast_walk','cast','hurt','guard','ko','victory'),terminal=249,blink_from=-1)
    clips['attack']['signal_frames']={'sound':'sweep','damage':'bridge_b'};clips['attack_sound']=0x804f
    for key,value in spec.get('clip_overrides',{}).items():
        if key not in clips:raise ValueError('Unknown character clip override')
        if key=='attack_sound':clips[key]=value
        else:clips[key].update(value)
    hit=dict(x=16,y=20,animation=dict(frames=[[ids[f'impact-{i:02}'],4] for i in range(1,4)],signals=[3],loop=False,terminal=249))
    products.update(battle.finish(dict(clips=clips,hit=hit,effect_frames={'inspection':[ids['idle'],ids['idle']]})))
    ui=Sprites(root+'/ui')
    if set(spec['ui_images'])!={'menu','record','shop_first','shop_second'}:raise ValueError('Missing character UI image')
    for name,file in spec['ui_images'].items():
        path=selected/file
        if not path.resolve().is_relative_to(selected.resolve()):raise ValueError('UI image escapes source')
        image=Image.open(path).convert('RGBA');expected=40 if name=='menu' else 32
        if image.size!=(expected,expected):raise ValueError('Invalid UI image size')
        ui.frames[name]={'parts':[ui.image(expected,expected,lambda x,y:(image.getpixel((x,y)),UNBOUND))]}
    products.update(ui.finish())
    return products,shared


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


def normalize(registry, files):
    """Publish declared RGBA character resources."""
    result = {}
    namespaces=set();compiled_presentations=set()
    for character in registry['characters']:
        key = character['presentation'];presentation = registry['presentations'][key]
        # Stable human-readable namespaces follow the source definition, not actor IDs.
        parts=character['definition_file'].split('/')
        name=parts[-2] if parts[-1]=='definition.json' else parts[-1].removesuffix('.json');root='characters/'+name
        if root in namespaces:raise ValueError('Duplicate character image namespace: '+root)
        namespaces.add(root)
        for area in (() if key in compiled_presentations else ('world','battle','ui')):
            resource = presentation[area];prefix = root + '/' + area
            if resource['format'] == 'rgba8':
                descriptor=json.loads(files[resource['file']]);product={}
                for field,suffix in [('pixels','.rgba'),('bindings','.roles')]:
                    product[prefix+suffix]=files[descriptor[field]];descriptor[field]=prefix+suffix
                product[prefix+'.json']=encode(descriptor)
            else:raise ValueError('Unknown source character image format: '+resource['format'])
            result.update(product)
            descriptor = dict(format='rgba8', file=prefix + '.json')
            if area == 'battle':
                descriptor.update(library=name, hit_kind=resource.get('actor', 0), finish_attack_clip=resource.get('finish_attack_clip', False))
            elif area == 'ui':
                glyphs = resource['name_glyphs']
                if 'name_map' in resource:
                    name_map=resource['name_map'];glyph_tiles=resource['glyph_tiles']
                else:
                    base = resource['name_tile'];name_map = [base + n for n in (0,1,4,5,2,3,6,7)]
                    glyph_tiles = [base, base + 4]
                descriptor.update(name_glyphs=glyphs, glyph_tiles=glyph_tiles, name_map=name_map,
                                  battle_name_background=resource.get('battle_name_background',0),
                                  shop_spacing=resource.get('shop_spacing', 32), record_spacing=resource.get('record_spacing', 32))
            presentation[area] = descriptor
        compiled_presentations.add(key)
        previous = character['definition_file'];character['definition_file'] = root + '/definition.json'
        result[character['definition_file']] = files[previous]
    return result
