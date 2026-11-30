"""Compile declarative character packages, isolated graphics and presentation references."""
import copy
import hashlib
import json
from pathlib import Path, PurePosixPath
import tempfile
import re


def output_name(name):
    if not isinstance(name,str) or not name or any(c in name for c in '\\:<>"|?*\x00') or any(ord(c)<32 for c in name):
        raise ValueError(f'Invalid character output path: {name!r}')
    path=PurePosixPath(name)
    if name=='.' or path.is_absolute() or any(part in ('.','..') for part in path.parts) or path.as_posix()!=name:
        raise ValueError(f'Character output path escapes namespace: {name}')
    devices={'CON','PRN','AUX','NUL'}|{f'{prefix}{n}' for prefix in ('COM','LPT') for n in range(1,10)}
    if any(part.endswith(('.', ' ')) or part.split('.')[0].upper() in devices for part in path.parts):
        raise ValueError(f'Invalid Windows character output path: {name}')
    return name


def source_file(root,name):
    # Authoring manifests may use ../ to share files inside a declared root.
    # Outputs are canonical; inputs are resolved and checked against that root.
    if not isinstance(name,str) or not name or any(c in name for c in '\\:<>"|?*\x00') or any(ord(c)<32 for c in name) or PurePosixPath(name).is_absolute():
        raise ValueError(f'Invalid character source path: {name!r}')
    path=(root/name).resolve()
    if not path.is_relative_to(root.resolve()) or not path.is_file():
        raise ValueError(f'Missing or escaping character source: {name}')
    return path


def read_source(root,name):
    def unique(pairs):
        result={}
        for key,value in pairs:
            if key in result:raise ValueError(f'Duplicate JSON key in {name}: {key}')
            result[key]=value
        return result
    return json.loads(source_file(root,name).read_text(encoding='utf-8'),object_pairs_hook=unique)


def read_character_manifest(source):
    manifest = read_source(source, 'characters/packages.json')
    if set(manifest) != {'schema', 'packages'} or manifest['schema'] != 3 or not isinstance(manifest['packages'], list):
        raise ValueError('Expected character manifest schema 3 with package-owned presentations')
    return manifest


def encode(document):
    return (json.dumps(document,ensure_ascii=False,indent=2)+'\n').encode('utf-8')


def validate_asset_sources(selected,spec):
    # Admit explicitly declared roots, then verify every file used by the codec.
    names={'battle/manifest.json'}
    names.update(f'world/frames/pose-{pose:02}.png' for pose in range(17))
    images=set()
    for name,file in spec['ui_images'].items():
        if not isinstance(name,str) or name in images:raise ValueError('Invalid UI image role')
        images.add(name);names.add(file)
    if images!={'menu','record','shop_first','shop_second'}:raise ValueError('Missing character UI images')
    names.update(f"{spec['impact_root']}/impact-{n:02}.png" for n in range(1,4))
    names.add(spec['native_frames'])
    revision=read_source(selected,spec['native_frames'])
    parent=PurePosixPath(spec['native_frames']).parent
    names.update((parent/row['file']).as_posix() for row in revision['frames'].values())
    return {source_file(selected,name).relative_to(selected.resolve()).as_posix():
            hashlib.sha256(source_file(selected,name).read_bytes()).hexdigest() for name in sorted(names)}


def compile_ui_names(manifest):
    """Validate name declarations and generate the runtime glyphs and tile maps."""
    from unicode_font import register
    presentations = {}
    for package in manifest['packages']:
        assets = package.get('assets')
        if (assets is not None) != ('resources' in package):
            raise ValueError(f"{package['key']}: an owned presentation needs assets and resources")
        if assets is not None:
            key = package['presentation']
            if key in presentations:
                raise ValueError(f'Duplicate character presentation: {key}')
            format = assets.get('format')
            required = {'format', 'source'}
            optional = set()
            if format == 'png_frames':
                required |= {'native_frames', 'palette_words', 'frame_base', 'impact_root', 'exclude_actions', 'ui_images'}
                optional.add('clip_overrides')
                if not isinstance(assets.get('native_frames'), str) or not assets['native_frames']:
                    raise ValueError(f"{package['key']}: PNG assets require native_frames")
            elif format != 'rgba8':
                raise ValueError(f"{package['key']}: unknown character image format {format!r}")
            if not required <= assets.keys() <= required | optional:
                raise ValueError(f"{package['key']}: invalid {format} asset fields")
            resources = package['resources']
            if set(resources) != {'battle', 'ui'} or not {'hit_kind', 'finish_attack_clip'} <= resources['battle'].keys() <= {'hit_kind', 'finish_attack_clip', 'trait_effects'}:
                raise ValueError(f"{package['key']}: invalid character presentation fields")
            if type(resources['battle']['hit_kind']) is not int or not 0 <= resources['battle']['hit_kind'] <= 255 or type(resources['battle']['finish_attack_clip']) is not bool:
                raise ValueError(f"{package['key']}: invalid character battle presentation")
            if 'trait_effects' in resources['battle'] and not isinstance(resources['battle']['trait_effects'], dict):
                raise ValueError(f"{package['key']}: trait_effects must be an object")
            presentations[key] = resources
    if any(package['presentation'] not in presentations for package in manifest['packages']):
        raise ValueError('Missing character presentation reference')

    glyphs, names, tile_owners = {}, {}, {}
    for key, presentation in presentations.items():
        location = f'{key}/ui'
        ui = presentation['ui']
        for field in ('name_glyphs', 'name_map', 'name_tile'):
            if field in ui:
                raise ValueError(f'{location}/{field}: declare a name and glyph_tiles instead')
        name = ui.get('name')
        if not isinstance(name, str) or not 1 <= len(name) <= 2:
            raise ValueError(f'{location}/name: character name must fit the two original display cells')
        tiles = ui.get('glyph_tiles')
        if not isinstance(tiles, list) or len(tiles) != 2 or any(type(tile) is not int or not 0 <= tile <= 2044 for tile in tiles):
            raise ValueError(f'{location}/glyph_tiles: expected two starting tiles in the range 0 to 2044')
        for field, minimum, maximum in (('battle_name_background', 0, 15), ('shop_spacing', 1, 32), ('record_spacing', 1, 32)):
            value = ui.get(field)
            if type(value) is not int or not minimum <= value <= maximum:
                raise ValueError(f'{location}/{field}: expected an integer in the range {minimum} to {maximum}')

        name_glyphs = [register(char, glyphs, f'{location}/name/{i}') for i, char in enumerate(name.ljust(2, '　'))]
        for base, glyph in zip(tiles, name_glyphs):
            for tile in range(base, base + 4):
                owner_base, owner_glyph, owner = tile_owners.setdefault(tile, (base, glyph, key))
                if (base, glyph) != (owner_base, owner_glyph):
                    raise ValueError(f'{location}/glyph_tiles: tile {tile} overlaps the name tiles of {owner}')
        left, right = tiles
        name_map = [left, left + 1, right, right + 1, left + 2, left + 3, right + 2, right + 3]
        names[key] = {'name_glyphs': name_glyphs, 'name_map': name_map}
    return glyphs, names


TRAIT_VFX_FIELDS = {
    'silent', 'dual_popup', 'combo_clip', 'charge_ring', 'hitstop_frames',
    'screen_shake', 'kill_shake', 'kill_flash_frames', 'target_flash',
    'spark_burst', 'overlay_burst', 'dash', 'guard_leap', 'item_cast',
    'retry_clip', 'weapon_recolor', 'status_icon',
}
OVERLAY_BURST_KINDS = {'star_spark', 'pierce_beam', 'sword_qi', 'impact_tint'}


def _check_int(value, minimum, maximum, location):
    if type(value) is not int or not minimum <= value <= maximum:
        raise ValueError(f'{location}: expected integer in {minimum}..{maximum}')
    return value


def _check_palette_word(word, location):
    if type(word) is not int or word < 0 or word & ~0xeee:
        raise ValueError(f'{location}: expected 12-bit MD palette word (0..0xeee)')
    return word


def _check_palette_list(words, location):
    if not isinstance(words, list) or not words or len(words) > 16:
        raise ValueError(f'{location}: expected 1..16 palette words')
    return [_check_palette_word(w, f'{location}/{i}') for i, w in enumerate(words)]


def _check_crop_rect(rect, location, *, sprite_local=False):
    if not isinstance(rect, list) or len(rect) != 4 or any(type(v) is not int for v in rect):
        raise ValueError(f'{location}: expected [x, y, width, height]')
    x, y, w, h = rect
    if w < 1 or h < 1 or w > 96 or h > 96:
        raise ValueError(f'{location}: crop size must be 1..96')
    if sprite_local:
        if x < 0 or y < 0 or x + w > 96 or y + h > 64:
            raise ValueError(f'{location}: crop rect outside 96x64 sprite bounds')
    else:
        if x < -64 or y < -64 or x + w > 96 or y + h > 96:
            raise ValueError(f'{location}: crop rect outside frame bounds')
    return rect


def _resolve_frame(ref, valid_ids, name_to_id, location):
    if type(ref) is int:
        key = str(ref)
        if key not in valid_ids:
            raise ValueError(f'{location}: unknown battle frame ID {ref}')
        return ref
    if isinstance(ref, str) and ref in name_to_id:
        return name_to_id[ref]
    raise ValueError(f'{location}: unknown battle frame reference {ref!r}')


def _check_clip_spec(clip, valid_ids, name_to_id, location):
    if not isinstance(clip, dict) or not {'frames'} <= clip.keys() <= {'frames', 'signals'}:
        raise ValueError(f'{location}: invalid clip fields')
    frames = clip.get('frames')
    if not isinstance(frames, list) or not frames:
        raise ValueError(f'{location}/frames: expected non-empty frame list')
    resolved = []
    for index, row in enumerate(frames):
        if not isinstance(row, list) or len(row) != 2:
            raise ValueError(f'{location}/frames/{index}: expected [frame, ticks]')
        fid = _resolve_frame(row[0], valid_ids, name_to_id, f'{location}/frames/{index}/0')
        ticks = _check_int(row[1], 1, 255, f'{location}/frames/{index}/1')
        resolved.append([fid, ticks])
    signals = clip.get('signals', [])
    if not isinstance(signals, list):
        raise ValueError(f'{location}/signals: expected list')
    for index, sig in enumerate(signals):
        _check_int(sig, 0, len(resolved), f'{location}/signals/{index}')
    return {'frames': resolved, 'signals': list(signals)}


def validate_and_resolve_trait_effects(trait_effects, character_id, valid_ids, name_to_id, battle_traits, battle_art, source_root, location):
    if not isinstance(trait_effects, dict):
        raise ValueError(f'{location}: trait_effects must be an object')
    defined_ids = {row['id'] for row in battle_traits['traits']}
    raw_bindings = battle_traits['characters'].get(str(character_id), [])
    bound_ids = {b['id'] if isinstance(b, dict) else b for b in raw_bindings}
    resolved = {}
    for tid_key, spec in trait_effects.items():
        if not isinstance(tid_key, str) or not re.fullmatch(r'[1-9][0-9]*', tid_key):
            raise ValueError(f'{location}/{tid_key}: invalid trait ID key')
        tid = int(tid_key)
        if tid > 65535 or tid not in defined_ids:
            raise ValueError(f'{location}/{tid_key}: unknown trait ID {tid}')
        if tid not in bound_ids:
            raise ValueError(f'{location}/{tid_key}: trait {tid} is not bound to character {character_id}')
        if not isinstance(spec, dict) or not spec or not spec.keys() <= TRAIT_VFX_FIELDS:
            raise ValueError(f'{location}/{tid_key}: invalid trait VFX fields')
        loc = f'{location}/{tid_key}'
        out = {}
        if 'silent' in spec:
            if type(spec['silent']) is not bool:
                raise ValueError(f'{loc}/silent: expected boolean')
            out['silent'] = spec['silent']
        if 'dual_popup' in spec:
            dp = spec['dual_popup']
            if not isinstance(dp, dict) or not {'delay_frames'} <= dp.keys() <= {'delay_frames', 'offset_x', 'offset_y'}:
                raise ValueError(f'{loc}/dual_popup: invalid fields')
            out['dual_popup'] = {
                'delay_frames': _check_int(dp['delay_frames'], 1, 30, f'{loc}/dual_popup/delay_frames'),
                'offset_x': _check_int(dp.get('offset_x', 0), -64, 64, f'{loc}/dual_popup/offset_x'),
                'offset_y': _check_int(dp.get('offset_y', 0), -64, 64, f'{loc}/dual_popup/offset_y'),
            }
        if 'combo_clip' in spec:
            out['combo_clip'] = _check_clip_spec(spec['combo_clip'], valid_ids, name_to_id, f'{loc}/combo_clip')
        if 'retry_clip' in spec:
            out['retry_clip'] = _check_clip_spec(spec['retry_clip'], valid_ids, name_to_id, f'{loc}/retry_clip')
        if 'charge_ring' in spec:
            cr = spec['charge_ring']
            if not isinstance(cr, dict) or set(cr) != {'pause_frames', 'color', 'radius_start', 'radius_end'}:
                raise ValueError(f'{loc}/charge_ring: invalid fields')
            out['charge_ring'] = {
                'pause_frames': _check_int(cr['pause_frames'], 1, 30, f'{loc}/charge_ring/pause_frames'),
                'color': _check_palette_word(cr['color'], f'{loc}/charge_ring/color'),
                'radius_start': _check_int(cr['radius_start'], 1, 32, f'{loc}/charge_ring/radius_start'),
                'radius_end': _check_int(cr['radius_end'], 1, 32, f'{loc}/charge_ring/radius_end'),
            }
        if 'hitstop_frames' in spec:
            out['hitstop_frames'] = _check_int(spec['hitstop_frames'], 0, 30, f'{loc}/hitstop_frames')
        for shake_key in ('screen_shake', 'kill_shake'):
            if shake_key in spec:
                sk = spec[shake_key]
                if not isinstance(sk, dict) or set(sk) != {'amplitude', 'frames'}:
                    raise ValueError(f'{loc}/{shake_key}: invalid fields')
                out[shake_key] = {
                    'amplitude': _check_int(sk['amplitude'], 1, 16, f'{loc}/{shake_key}/amplitude'),
                    'frames': _check_int(sk['frames'], 1, 60, f'{loc}/{shake_key}/frames'),
                }
        if 'kill_flash_frames' in spec:
            out['kill_flash_frames'] = _check_int(spec['kill_flash_frames'], 0, 30, f'{loc}/kill_flash_frames')
        if 'target_flash' in spec:
            tf = spec['target_flash']
            if not isinstance(tf, dict) or set(tf) != {'frames', 'color', 'alpha'}:
                raise ValueError(f'{loc}/target_flash: invalid fields')
            out['target_flash'] = {
                'frames': _check_int(tf['frames'], 1, 30, f'{loc}/target_flash/frames'),
                'color': _check_palette_word(tf['color'], f'{loc}/target_flash/color'),
                'alpha': _check_int(tf['alpha'], 1, 255, f'{loc}/target_flash/alpha'),
            }
        if 'spark_burst' in spec:
            sb = spec['spark_burst']
            req = {'delay_frames', 'duration_frames', 'source_frames', 'crop_rect', 'normal_palette', 'kill_palette'}
            if not isinstance(sb, dict) or set(sb) != req:
                raise ValueError(f'{loc}/spark_burst: invalid fields')
            if not isinstance(sb['source_frames'], list) or not sb['source_frames']:
                raise ValueError(f'{loc}/spark_burst/source_frames: expected non-empty list')
            out['spark_burst'] = {
                'delay_frames': _check_int(sb['delay_frames'], 0, 30, f'{loc}/spark_burst/delay_frames'),
                'duration_frames': _check_int(sb['duration_frames'], 1, 60, f'{loc}/spark_burst/duration_frames'),
                'source_frames': [_resolve_frame(f, valid_ids, name_to_id, f'{loc}/spark_burst/source_frames/{i}') for i, f in enumerate(sb['source_frames'])],
                'crop_rect': _check_crop_rect(sb['crop_rect'], f'{loc}/spark_burst/crop_rect'),
                'normal_palette': _check_palette_list(sb['normal_palette'], f'{loc}/spark_burst/normal_palette'),
                'kill_palette': _check_palette_list(sb['kill_palette'], f'{loc}/spark_burst/kill_palette'),
            }
        if 'overlay_burst' in spec:
            ob = spec['overlay_burst']
            if not isinstance(ob, dict) or not {'kind', 'duration_frames', 'palette'} <= ob.keys() <= {'kind', 'duration_frames', 'palette', 'frames', 'delay_frames'}:
                raise ValueError(f'{loc}/overlay_burst: invalid fields')
            if ob['kind'] not in OVERLAY_BURST_KINDS:
                raise ValueError(f'{loc}/overlay_burst/kind: unknown kind {ob["kind"]!r}')
            entry = {
                'kind': ob['kind'],
                'duration_frames': _check_int(ob['duration_frames'], 1, 60, f'{loc}/overlay_burst/duration_frames'),
                'delay_frames': _check_int(ob.get('delay_frames', 0), 0, 30, f'{loc}/overlay_burst/delay_frames'),
                'palette': _check_palette_list(ob['palette'], f'{loc}/overlay_burst/palette'),
            }
            if 'frames' in ob:
                if not isinstance(ob['frames'], list) or not ob['frames']:
                    raise ValueError(f'{loc}/overlay_burst/frames: expected non-empty list')
                entry['frames'] = [_resolve_frame(f, valid_ids, name_to_id, f'{loc}/overlay_burst/frames/{i}') for i, f in enumerate(ob['frames'])]
            out['overlay_burst'] = entry
        if 'dash' in spec:
            ds = spec['dash']
            if not isinstance(ds, dict) or set(ds) != {'frames', 'step_x', 'afterimage'}:
                raise ValueError(f'{loc}/dash: invalid fields')
            ai = ds['afterimage']
            if not isinstance(ai, dict) or set(ai) != {'layers', 'lag_frames', 'alphas', 'fade_frames', 'tint_rgb'}:
                raise ValueError(f'{loc}/dash/afterimage: invalid fields')
            layers = _check_int(ai['layers'], 1, 6, f'{loc}/dash/afterimage/layers')
            if not isinstance(ai['alphas'], list) or len(ai['alphas']) != layers:
                raise ValueError(f'{loc}/dash/afterimage/alphas: length must equal layers')
            if not isinstance(ai['tint_rgb'], list) or len(ai['tint_rgb']) != 3:
                raise ValueError(f'{loc}/dash/afterimage/tint_rgb: expected [r, g, b]')
            out['dash'] = {
                'frames': _check_int(ds['frames'], 1, 30, f'{loc}/dash/frames'),
                'step_x': _check_int(ds['step_x'], -16, 16, f'{loc}/dash/step_x'),
                'afterimage': {
                    'layers': layers,
                    'lag_frames': _check_int(ai['lag_frames'], 1, 10, f'{loc}/dash/afterimage/lag_frames'),
                    'alphas': [_check_int(a, 1, 255, f'{loc}/dash/afterimage/alphas/{i}') for i, a in enumerate(ai['alphas'])],
                    'fade_frames': _check_int(ai['fade_frames'], 1, 30, f'{loc}/dash/afterimage/fade_frames'),
                    'tint_rgb': [_check_int(c, 0, 255, f'{loc}/dash/afterimage/tint_rgb/{i}') for i, c in enumerate(ai['tint_rgb'])],
                },
            }
        if 'guard_leap' in spec:
            gl = spec['guard_leap']
            req = {'windup_frame', 'approach_frames', 'guard_frame', 'counter_frames', 'retreat_frames', 'durations_by_distance', 'show_notice'}
            if not isinstance(gl, dict) or set(gl) != req:
                raise ValueError(f'{loc}/guard_leap: invalid fields')
            if type(gl['show_notice']) is not bool or gl['show_notice']:
                raise ValueError(f'{loc}/guard_leap/show_notice: ally guard must not show trait notice banner')
            for fk in ('approach_frames', 'retreat_frames'):
                if not isinstance(gl[fk], list) or not gl[fk]:
                    raise ValueError(f'{loc}/guard_leap/{fk}: expected non-empty list')
            if not isinstance(gl['durations_by_distance'], list) or len(gl['durations_by_distance']) != 3:
                raise ValueError(f'{loc}/guard_leap/durations_by_distance: expected 3 durations')
            counter = _check_clip_spec({'frames': gl['counter_frames']}, valid_ids, name_to_id, f'{loc}/guard_leap/counter_frames')
            out['guard_leap'] = {
                'windup_frame': _resolve_frame(gl['windup_frame'], valid_ids, name_to_id, f'{loc}/guard_leap/windup_frame'),
                'approach_frames': [_resolve_frame(f, valid_ids, name_to_id, f'{loc}/guard_leap/approach_frames/{i}') for i, f in enumerate(gl['approach_frames'])],
                'guard_frame': _resolve_frame(gl['guard_frame'], valid_ids, name_to_id, f'{loc}/guard_leap/guard_frame'),
                'counter_frames': counter['frames'],
                'retreat_frames': [_resolve_frame(f, valid_ids, name_to_id, f'{loc}/guard_leap/retreat_frames/{i}') for i, f in enumerate(gl['retreat_frames'])],
                'durations_by_distance': [_check_int(d, 1, 60, f'{loc}/guard_leap/durations_by_distance/{i}') for i, d in enumerate(gl['durations_by_distance'])],
                'show_notice': False,
            }
        if 'item_cast' in spec:
            ic = spec['item_cast']
            if not isinstance(ic, dict) or set(ic) != {'frames', 'tint_frames', 'tint_color'}:
                raise ValueError(f'{loc}/item_cast: invalid fields')
            clip = _check_clip_spec({'frames': ic['frames']}, valid_ids, name_to_id, f'{loc}/item_cast')
            out['item_cast'] = {
                'frames': clip['frames'],
                'tint_frames': _check_int(ic['tint_frames'], 0, 30, f'{loc}/item_cast/tint_frames'),
                'tint_color': _check_palette_word(ic['tint_color'], f'{loc}/item_cast/tint_color'),
            }
        if 'weapon_recolor' in spec:
            wr = spec['weapon_recolor']
            if not isinstance(wr, dict) or not {'crop_rect', 'element_palettes'} <= set(wr) <= {'crop_rect', 'frame_rects', 'element_palettes'}:
                raise ValueError(f'{loc}/weapon_recolor: invalid fields')
            ep = wr['element_palettes']
            if not isinstance(ep, dict) or not ep:
                raise ValueError(f'{loc}/weapon_recolor/element_palettes: expected element map')
            checked_ep = {}
            for elem_key, words in ep.items():
                if not isinstance(elem_key, str) or elem_key not in {'1', '2', '3', '4', '5'}:
                    raise ValueError(f'{loc}/weapon_recolor/element_palettes/{elem_key}: invalid element ID')
                checked_ep[elem_key] = _check_palette_list(words, f'{loc}/weapon_recolor/element_palettes/{elem_key}')
            wr_out = {
                'crop_rect': _check_crop_rect(wr['crop_rect'], f'{loc}/weapon_recolor/crop_rect', sprite_local=True),
                'element_palettes': checked_ep,
            }
            if 'frame_rects' in wr:
                fr = wr['frame_rects']
                if not isinstance(fr, dict) or not fr:
                    raise ValueError(f'{loc}/weapon_recolor/frame_rects: expected non-empty map')
                checked_fr = {}
                for fk, rect in fr.items():
                    fid = _resolve_frame(int(fk) if isinstance(fk, str) and fk.isdigit() else fk, valid_ids, name_to_id, f'{loc}/weapon_recolor/frame_rects/{fk}')
                    checked_fr[str(fid)] = _check_crop_rect(rect, f'{loc}/weapon_recolor/frame_rects/{fk}', sprite_local=True)
                wr_out['frame_rects'] = checked_fr
            out['weapon_recolor'] = wr_out
        if 'status_icon' in spec:
            si = spec['status_icon']
            if not isinstance(si, dict) or not {'icon'} <= si.keys() <= {'icon', 'source_effect', 'source_frame', 'height'}:
                raise ValueError(f'{loc}/status_icon: invalid fields')
            icon_name = si['icon']
            if icon_name not in {'feng', 'po'}:
                raise ValueError(f'{loc}/status_icon/icon: unknown status icon {icon_name!r}')
            height = _check_int(si.get('height', 18), 1, 32, f'{loc}/status_icon/height')
            if icon_name == 'po' and source_root is not None:
                source_file(source_root, 'graphics/battle/trait_po.png')
            if 'source_effect' in si or 'source_frame' in si:
                eff_id = str(_check_int(si.get('source_effect'), 0, 65535, f'{loc}/status_icon/source_effect'))
                frm_id = str(_check_int(si.get('source_frame'), 0, 65535, f'{loc}/status_icon/source_frame'))
                if battle_art is not None:
                    if eff_id not in battle_art.get('skill_effects', {}):
                        raise ValueError(f'{loc}/status_icon/source_effect: unknown effect {eff_id}')
                    if frm_id not in battle_art.get('frames', {}):
                        raise ValueError(f'{loc}/status_icon/source_frame: unknown frame {frm_id}')
            out['status_icon'] = {k: v for k, v in si.items()}
            out['status_icon']['height'] = height
        resolved[tid_key] = out
    return resolved


def compile_trait_status_icons(source, documents, resource_files):
    from PIL import Image
    from character_runtime import Sprites, UNBOUND, rgb, tile_pixel
    art = documents['original_battle_art.json']
    effect = art['skill_effects']['26']
    frame = art['frames']['327']
    part = frame['parts'][0]
    w, h = part['width'], part['height']
    attr = part['attribute']
    first_tile = (attr & 0x7FF) - 0x41B
    bank_file = art['banks'][effect['tiles']]['file']
    tiles = resource_files[bank_file]
    colors = [(0, 0, 0, 0)] * 3 + [(*rgb(word), 255) for word in effect['palette']]
    feng_raw = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    for y in range(h):
        sy = h - 1 - y if attr & 0x1000 else y
        for x in range(w):
            sx = w - 1 - x if attr & 0x800 else x
            tile = first_tile + (sx // 8) * (h // 8) + sy // 8
            c = tile_pixel(tiles, tile, sx % 8, sy % 8)
            if c:
                feng_raw.putpixel((x, y), colors[c])
    bbox = feng_raw.getbbox()
    if not bbox:
        raise ValueError('Effect 26 frame 327 produced an empty glyph')
    cropped = feng_raw.crop(bbox)
    cw, ch = cropped.size
    scaled_w = max(1, round(cw * 18 / ch))
    scaled = cropped.resize((scaled_w, 18), Image.NEAREST)
    feng_box_w = max(18, scaled_w)
    feng_img = Image.new('RGBA', (feng_box_w, 18), (0, 0, 0, 0))
    feng_img.paste(scaled, ((feng_box_w - scaled_w) // 2, 0))

    po_path = source_file(source, 'graphics/battle/trait_po.png')
    po_img = Image.open(po_path).convert('RGBA')
    if po_img.height != 18 or not 1 <= po_img.width <= 32:
        raise ValueError('graphics/battle/trait_po.png must be 18px high and 1..32px wide')

    sprites = Sprites('assets/battle/trait_status_icons')
    for key, image in (('feng', feng_img), ('po', po_img)):
        px = image.load()
        sprites.frames[key] = {
            'parts': [sprites.image(image.width, image.height, lambda x, y, p=px: (p[x, y], UNBOUND),
                                    x=-(image.width // 2), y=-1, cost=1)]
        }
    return sprites.finish()


def compile_rgba_art(source, directory, prefix, inputs, battle_art, resource_files, battle_actor_id):
    from character_runtime import compose_flare
    products = {}
    for area in ('world', 'battle', 'ui'):
        source_prefix = f'{directory}/{area}'
        target = f'{prefix}/{area}'
        descriptor_path = source_prefix + '.json'
        descriptor = read_source(source, descriptor_path)
        if descriptor.get('schema') != 1 or descriptor.get('format') != 'rgba8':
            raise ValueError(f'Invalid character RGBA descriptor: {descriptor_path}')
        inputs['editable/'+descriptor_path] = hashlib.sha256(source_file(source, descriptor_path).read_bytes()).hexdigest()
        raster = {}
        for field, suffix in (('pixels', '.rgba'), ('bindings', '.roles')):
            path = source_prefix + suffix
            data = source_file(source, path).read_bytes()
            inputs['editable/'+path] = hashlib.sha256(data).hexdigest()
            raster[field] = data
            descriptor[field] = target + suffix
        if area == 'battle' and battle_art['party'].get(str(battle_actor_id)) and 'flare' in descriptor['clips']:
            raster['pixels'], raster['bindings'] = compose_flare(
                descriptor, raster['pixels'], raster['bindings'], battle_art, resource_files)
        for field, data in raster.items():
            products[descriptor[field]] = data
        products[target + '.json'] = encode(descriptor)
    return products


def compile_packages(source,documents,resource_files):
    from character_source import compile_character, validate_experience
    manifest_path='characters/packages.json'
    manifest=read_character_manifest(source)
    experience=read_source(source,'characters/experience.json')
    validate_experience(experience)
    name_glyphs, names = compile_ui_names(manifest)
    from unicode_font import register
    for suffix in 'KMBTPE':register(suffix,name_glyphs,'character number units')
    manifest_digest=hashlib.sha256(source_file(source,manifest_path).read_bytes()).hexdigest()
    additions={};replacements={};keys=set()
    characters=[];presentations={}
    used_ids=set();world_ids=set();battle_ids=set();libraries=set()
    battle_art=documents['original_battle_art.json']
    shared=list(battle_art['party_palette'])
    has_png_assets=False
    dependencies={}
    document_inputs=['original_field.json','original_battle_art.json']
    document_digests={name:hashlib.sha256(encode(documents[name])).hexdigest() for name in document_inputs}
    occupied={name.casefold() for name in resource_files}
    def put(name,data):
        name=output_name(name)
        if name.casefold() in occupied:
            raise ValueError(f'Duplicate character output: {name}')
        occupied.add(name.casefold())
        additions[name]=data
    for package in manifest['packages']:
        key=package['key']
        if not isinstance(key,str) or not re.fullmatch(r'[a-z][a-z0-9_-]*',key) or key in keys:
            raise ValueError(f'Duplicate or invalid character package key: {key}')
        keys.add(key)
        inputs={'editable/'+manifest_path:manifest_digest}
        if 'story' in package:raise ValueError('Story programs must be declared independently')
        assets=package.get('assets')
        dependencies[key]={'asset_root':assets['source'] if assets else None, 'files':inputs, 'documents':document_digests}
        definition=package['definition']
        codec=definition['codec']
        if codec!='v13':raise ValueError('Unknown character definition codec: '+codec)
        definition_source=definition['source']
        inputs['editable/'+definition_source]=hashlib.sha256(source_file(source,definition_source).read_bytes()).hexdigest()
        compiled,progression,excluded=compile_character(read_source(source,definition_source),package,documents['skills.json'],documents['items.json'])
        for field,seen,maximum in [('id',used_ids,255),('world_actor_id',world_ids,127),
                                   ('battle_actor_id',battle_ids,127)]:
            value=package[field]
            if type(value) is not int or value<1 or value>maximum or value in seen:
                raise ValueError(f'Invalid or duplicate character {field}: {value}')
            seen.add(value)
        if 'inventory' in package:
            raise ValueError(f'Legacy inventory block on character package: {key}')
        if compiled.get('actor_id')!=package['id']:
            raise ValueError(f'Character definition identity/source mismatch: {key}')
        definition_output=PurePosixPath(output_name(definition['output']))
        if len(definition_output.parts)!=3 or definition_output.parts[0]!='characters' or definition_output.name!='definition.json':
            raise ValueError(f'Invalid character definition namespace: {key}')
        put(definition_output.as_posix(),encode(compiled))
        entry={name:package[name] for name in ('id','world_actor_id','battle_actor_id','presentation')}
        entry['definition_file']=definition['output']
        entry.update(definition_format='character-rules-v3',special_progression=progression,
            excluded_skills=excluded)
        characters.append(entry)
        if assets is None:
            continue
        directory=assets['source']
        prefix=definition_output.parent.as_posix()
        library=definition_output.parent.name
        if library in libraries:raise ValueError('Duplicate battle frame library')
        libraries.add(library)
        if assets['format']=='rgba8':
            products=compile_rgba_art(source,directory,prefix,inputs,battle_art,resource_files,package['battle_actor_id'])
        else:
            from character_runtime import authored
            selected=(source/directory).resolve()
            if not selected.is_relative_to(source.resolve()):
                raise ValueError(f'Character asset root escapes source: {key}')
            inputs.update({'graphics/'+name:digest for name,digest in validate_asset_sources(selected,assets).items()})
            words=assets['palette_words']
            if not isinstance(words,list) or not 16<=len(words)<=256 or words[0]!=0 or any(type(w)is not int or w<0 or w&~0xeee for w in words):raise ValueError('Invalid indexed source palette words')
            if type(assets['frame_base'])is not int or not 1<=assets['frame_base']<=65535:raise ValueError('Invalid character frame base')
            products,shared=authored(selected,assets,shared,prefix)
            has_png_assets=True
        for name,data in products.items():put(name,data)
        resources=package['resources']
        ui=resources['ui']
        battle_spec={k:v for k,v in resources['battle'].items() if k!='trait_effects'}
        if 'trait_effects' in resources['battle']:
            descriptor=json.loads(products[prefix+'/battle.json'])
            valid_ids=set(descriptor['frames'])
            name_to_id={}
            for fid,fentry in descriptor['frames'].items():
                fname=fentry.get('name')
                if isinstance(fname,str) and fname not in name_to_id:
                    name_to_id[fname]=int(fid)
            battle_spec['trait_effects']=validate_and_resolve_trait_effects(
                resources['battle']['trait_effects'],package['id'],valid_ids,name_to_id,
                documents['battle_traits.json'],battle_art,source,f"{package['key']}/resources/battle/trait_effects")
        presentation={area:{'format':'rgba8','file':prefix+'/'+area+'.json'} for area in ('world','battle','ui')}
        presentation['battle'].update(library=library,**battle_spec)
        name=names[package['presentation']]
        presentation['ui'].update(name_glyphs=name['name_glyphs'],glyph_tiles=ui['glyph_tiles'],name_map=name['name_map'],
                                  battle_name_background=ui['battle_name_background'],
                                  shop_spacing=ui['shop_spacing'],record_spacing=ui['record_spacing'])
        presentations[package['presentation']]=presentation
    if has_png_assets:put('assets/shared_party_palette.json',encode({'schema':1,'original_count':16,'colors':shared}))
    for name,data in compile_trait_status_icons(source,documents,resource_files).items():
        put(name,data)
    if name_glyphs:
        font=json.loads(replacements.get('font_glyphs.json',resource_files['font_glyphs.json']))
        bank=font['glyphs']
        for identity,rows in name_glyphs.items():
            if identity in bank and bank[identity]!=rows:raise ValueError('Conflicting character-name Unicode bitmap: '+identity)
            bank[identity]=rows
        replacements['font_glyphs.json']=encode(font)
    registry={'schema':3,'characters':characters,'presentations':presentations,'experience':experience,
              'status_icons':'assets/battle/trait_status_icons.json'}
    registry['source_dependencies']=dependencies
    interface=copy.deepcopy(documents['original_interface.json'])
    for field in ('portraits','portrait_map','names','record_portraits','record_palette'):
        interface['menu'].pop(field,None)
    for field in list(interface['menu']):
        if field.startswith('record_actor_'):del interface['menu'][field]
    interface['shop'].pop('portraits',None)
    replacements['original_interface.json']=encode(interface)
    battle_art=copy.deepcopy(documents['original_battle_art.json']);battle_art['party']={}
    replacements['original_battle_art.json']=encode(battle_art)
    put('character_packages.json',encode(registry))
    return additions,replacements


def validate_registry(registry,files):
    """Check descriptor references and local frames independently of their owner."""
    from character_source import VALUE_MAX, validate_experience, validate_growth
    from story_schema import fields
    def integer(value,minimum,maximum,field):
        if type(value) is not int or not minimum<=value<=maximum:
            raise ValueError(f'Invalid character definition field: {field}')
        return value
    if registry.get('schema')!=3:raise ValueError('Invalid character registry schema')
    validate_experience(registry['experience'])
    if 'source_rom_sha256' in registry:raise ValueError('Character registry cannot use ROM identity')
    libraries=set()
    seen_ids={'id':set(),'world_actor_id':set(),'battle_actor_id':set()}
    skills_ids={row['id'] for row in json.loads(files['skills.json'])['skills']};skill_maximum=max(skills_ids)
    battle_traits=json.loads(files['battle_traits.json']) if 'battle_traits.json' in files else None
    battle_art=json.loads(files['original_battle_art.json']) if 'original_battle_art.json' in files else None
    status_icons_file=registry.get('status_icons')
    if status_icons_file is not None:
        if output_name(status_icons_file) not in files:
            raise ValueError('Missing compiled trait status icons descriptor')
        icon_doc=json.loads(files[status_icons_file])
        if icon_doc.get('schema')!=1 or icon_doc.get('format')!='rgba8' or not {'feng','po'}<=set(icon_doc.get('frames',{})):
            raise ValueError('Invalid trait status icons descriptor')
        for icon_key in ('feng','po'):
            parts=icon_doc['frames'][icon_key]['parts']
            if len(parts)!=1 or parts[0]['height']!=18:
                raise ValueError(f'Trait status icon {icon_key!r} must be 18px high')
    presentation_frame_ids={}
    for key,presentation in registry['presentations'].items():
        for area in ('world','ui','battle'):
            resource=presentation[area]
            if resource['format']!='rgba8':raise ValueError(f'Unknown character {area} format: {key}')
            if output_name(resource['file']) not in files:raise ValueError(f'Missing character {area} file: {key}')
            descriptor=json.loads(files[resource['file']])
            if descriptor.get('schema')!=1 or descriptor.get('format')!='rgba8':raise ValueError('Invalid RGBA sprite descriptor')
            pixels=files[output_name(descriptor['pixels'])];bindings=files[output_name(descriptor['bindings'])]
            if len(pixels)%4 or len(bindings)!=len(pixels)//2:raise ValueError('Invalid RGBA sprite asset length')
            for frame in descriptor['frames'].values():
                if not frame['parts'] or len(frame['parts'])>80:raise ValueError('Invalid RGBA sprite parts')
                for part in frame['parts']:
                    w,h,offset=part['width'],part['height'],part['offset']
                    if any(type(v) is not int for v in (w,h,offset)) or not 1<=w<=512 or not 1<=h<=512 or not 0<=offset<=len(pixels)//4-w*h:
                        raise ValueError('RGBA sprite image outside bank')
            if area=='battle':
                library=resource['library']
                if library in libraries:raise ValueError('Duplicate battle frame library')
                libraries.add(library)
                presentation_frame_ids[key]=set(descriptor['frames'])
                clips=[clip for clip in descriptor['clips'].values() if isinstance(clip,dict)]
                if 'hit' in descriptor:clips.append(descriptor['hit']['animation'])
                for clip in clips:
                    if not clip['frames']:raise ValueError('Empty character animation')
                    for frame,ticks in clip['frames']:
                        if str(frame) not in descriptor['frames'] or type(ticks) is not int or not 1<=ticks<=255:raise ValueError('Invalid character animation frame/timing')
                    if any(type(n) is not int or not 0<=n<=len(clip['frames']) for n in clip['signals']):raise ValueError('Invalid character animation signal')
    for character in registry['characters']:
        identity=f"character {character.get('id')!r}"
        for field,maximum in (('id',255),('world_actor_id',127),('battle_actor_id',127)):
            integer(character.get(field),1,maximum,f'{identity}/{field}')
        for field in ('id','world_actor_id','battle_actor_id'):
            if character[field] in seen_ids[field]:raise ValueError(f'Duplicate character {field}: {character[field]}')
            seen_ids[field].add(character[field])
        if {'storage_row','rules_metadata','recruitment'} & character.keys():raise ValueError('Character registry contains legacy binding metadata')
        if character.get('definition_format')!='character-rules-v3' or 'definition_file' not in character:raise ValueError('Missing unified character definition')
        if character['presentation'] not in registry['presentations']:raise ValueError('Missing character presentation reference')
        battle_res=registry['presentations'][character['presentation']]['battle']
        if 'trait_effects' in battle_res and battle_traits is not None:
            validate_and_resolve_trait_effects(
                battle_res['trait_effects'],character['id'],presentation_frame_ids[character['presentation']],{},
                battle_traits,battle_art,None,f"{character['presentation']}/battle/trait_effects")
        if 'definition_file' in character and character['definition_file'] not in files:raise ValueError('Missing character definition reference')
        definition=json.loads(files[character['definition_file']])
        fields(definition,('schema','actor_id','name','weapon_types','initial','growth','special_progression','special_notifications','excluded_skills'))
        if definition.get('schema')!=3 or definition.get('actor_id')!=character['id']:
            raise ValueError('Invalid native character definition')
        weapon_types=definition['weapon_types']
        if not isinstance(weapon_types,list) or not weapon_types or len(weapon_types)!=len(set(weapon_types)) or any(w not in {'sword','bow','blade','spear'} for w in weapon_types):
            raise ValueError(f'Invalid character weapon_types: {identity}')
        initial=definition['initial']
        fields(initial,('level','equipment_ids','tactic_slots'))
        integer(initial.get('level'),1,VALUE_MAX,f'{identity}/initial.level')
        for field,count in (('equipment_ids',6),('tactic_slots',30)):
            values=initial.get(field)
            if not isinstance(values,list) or len(values)!=count:
                raise ValueError(f'Invalid character definition array: {identity}/initial.{field}')
            maximum=skill_maximum if field=='tactic_slots' else 65535
            for value in values:integer(value,0,maximum,f'{identity}/initial.{field}')
        validate_growth(definition['growth'])
        progression=character['special_progression']
        if not isinstance(progression,list) or not progression:
            raise ValueError(f'Missing character special progression: {identity}')
        boundary=0
        for row in progression:
            next_level=integer(row.get('level_upper_bound'),1,99,f'{identity}/special.level_upper_bound')
            if next_level<=boundary:raise ValueError(f'Character special levels out of order: {identity}')
            integer(row.get('skill'),0,skill_maximum,f'{identity}/special.skill')
            boundary=next_level
        if boundary!=99:raise ValueError(f'Character special progression must cover level 99: {identity}')
        excluded=character['excluded_skills']
        if not isinstance(excluded,list) or len(excluded)!=len(set(excluded)):
            raise ValueError(f'Invalid or duplicate excluded character skill: {identity}')
        for skill in excluded:integer(skill,0,skill_maximum,f'{identity}/excluded_skills')
        if 'story_file' in character or 'font_file' in character:raise ValueError('Story programs must use the independent story registry')
