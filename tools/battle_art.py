"""Compile the baked battle images and the authored enemy images into RGBA sprite banks.

Battle images live in four manifests under `graphics`: enemies, battle effects, battle backgrounds
and battle foregrounds. Every frame the playback can request must have an image, and no other image
may be declared, so a missing or stale image fails the build instead of the battle.

usage: battle_art.py <editable_assets>   (validate every manifest against the battle art table)
"""
import sys
from pathlib import Path

from character_runtime import UNBOUND, Sprites
from resource_pipeline import read_json
from sprite_sheets import Images, Probe, manifest

# Lists of [r, g, b] colors in the battle art table, by field name.
COLOR_FIELDS = frozenset({
    'palette', 'party_palette', 'enemy_palette', 'black_background', 'bright_colors', 'flash_colors',
    'pink_colors', 'pulse_colors', 'reveal_colors', 'white_colors', 'enemy_ko_colors', 'popup_colors',
})
# Full-screen images (portraits, curtains, fields) each effect family draws, by family.
LAYER_FAMILIES = {
    'summon_portrait': ('portrait',), 'serpent_scene': ('portrait',), 'sword_servant': ('portrait',),
    'wind_portrait': ('portrait',), 'monk_scene': ('portrait',), 'ice_queen': ('portrait',),
    'sky_figure': ('portrait',),
    'summon_scene': ('curtain', 'scene_0', 'scene_1', 'scene_2', 'scene_3', 'scene_4'),
    'ice_veil': ('reveal', 'solid', 'veil'), 'row_storm': ('middle', 'solid', 'field'),
    'poison_mist': ('overlay',),
}
INSPECTION = ('colon', 'digit_unknown', *(f'digit_{digit}' for digit in range(10)))
STAGE_COUNTS = {'sword_servant': 3, 'ice_queen': 1, 'monk_scene': 3, 'sky_figure': 1, 'row_storm': 1, 'ice_veil': 1, 'wind_field': 1, 'seven_orbs': 1, 'sweeping_rider': 2, 'rising_shower': 1, 'alternating_volley': 6}
RESTORE_TIMING_FIELDS = ('restore_delay', 'restore_cycles')


def validate_restore_timing(effect, location):
    """Palette restore timing is optional except for centered sigils, but an authored value must be usable."""
    for key in RESTORE_TIMING_FIELDS:
        if key not in effect:
            continue
        value = effect[key]
        if type(value) is not int or not 1 <= value <= 255:
            raise ValueError(f'{location}/{key}: expected an integer in 1..255')
    if effect.get('family') == 'centered_sigils' and 'restore_cycles' not in effect:
        raise ValueError(f'{location}/restore_cycles: centered sigils require an explicit cycle count')


def validate_restore_tables(art):
    for section in ('skill_effects', 'item_effects'):
        for identity, effect in art[section].items():
            validate_restore_timing(effect, f'battle_art.json/{section}/{identity}')


def effect_frames(effect):
    """Every frame number the playback can show for one skill or item effect."""
    stages = effect.get('stage_frames', [])
    family = effect['family']
    if (not isinstance(stages, list) or len(stages) != STAGE_COUNTS.get(family, 0) or
            any(type(key) is not int or key <= 0 for key in stages)):
        raise ValueError(f'{family}: invalid stage_frames')
    found = set(stages)
    if 'frame' in effect:
        found.add(effect['frame'])
    if 'orbit_frames' in effect:
        found.update(effect['orbit_frames'])
    for key, value in effect.items():
        if key == 'animation' or key == 'animations' or key.endswith('_animation'):
            for clip in value if isinstance(value, list) else [value]:
                found.update(row[0] for row in clip['frames'])
    family = effect['family']
    if family == 'rock_volley':
        found.update(row[3] for row in effect['placements'])
        found.update(row[2] for row in effect['debris'])
    elif family == 'snow_field':
        found.update(row[4] for row in effect['snowflakes'])
    elif family == 'sky_figure':
        for row in effect['placements']:
            if len(row) != 5:
                raise ValueError('sky_figure requires three explicit placement frames')
            found.update(row[2:])
    elif family == 'serpent_scene':
        found.update(row[2] for row in effect['placements'])
    return found


def _clip_frames(clip):
    return {row[0] for row in clip['frames']}


def check_authored_frame(identity, enemy, sheet, location):
    """An authored picture must cover the frame the battle art table declares for its enemy."""
    if sheet.width < enemy['width'] or sheet.height < enemy['height']:
        raise ValueError(f'{location}: the picture is {sheet.width}x{sheet.height}, too small for the '
                         f'{enemy["width"]}x{enemy["height"]} frame of enemy {identity}')


def required_groups(art):
    """Frame images and full-screen layers the playback of `art` can request."""
    groups = {'presentation': {101}, 'presentation_digits': set(range(10)), 'summon_prelude': set()}
    for clip in art['summon_prelude'].values():
        if isinstance(clip, dict) and 'frames' in clip:
            groups['summon_prelude'] |= _clip_frames(clip)
    for clip in art['presentation']['status_animations']:
        groups['presentation'] |= _clip_frames(clip)
    for kind, hit in enumerate(art['hits']):
        if hit is not None:
            groups[f'hit_{kind}'] = _clip_frames(hit['animation'])
    for item, effect in art['item_effects'].items():
        groups[f'item_{item}'] = effect_frames(effect)
    for skill, effect in art['skill_effects'].items():
        groups[f'skill_{skill}'] = effect_frames(effect)
    layers = set()
    for skill, effect in art['skill_effects'].items():
        for name in LAYER_FAMILIES.get(effect['family'], ()):
            layers.add(f'skill_{skill}/{name}')
        if effect['family'] == 'sky_figure':
            layers.update(f'skill_{skill}/row_{value}' for value in effect['row_pattern'])
        if effect['family'] == 'inspection':
            layers.update(f'skill_{skill}/{name}' for name in INSPECTION)
    return groups, layers


def enemy_images(source, enemies):
    """Yield (identity, enemy definition, file name, RGBA preview) for every enemy."""
    folder = source / 'graphics' / 'enemies'
    entries = manifest(folder, 'enemy image', 'enemies', 2)['enemies']
    missing = sorted(set(enemies) - set(entries), key=int)
    unknown = sorted(set(entries) - set(enemies), key=int)
    if missing or unknown:
        raise ValueError(f'{folder / "manifest.json"}: enemies without an image {missing[:8]}, unknown {unknown[:8]}')
    images = Images(source)
    for identity, entry in entries.items():
        location = f'{folder / "manifest.json"}: enemy {identity}'
        if not isinstance(entry, dict):
            raise ValueError(f'{location}: invalid image entry')
        sheet = images.sheet(folder, entry.get('file'), location)
        if sheet.mode == 'RGBA':
            # An authored picture is one hard-edged silhouette inside the battle viewport.
            histogram = [0] * 256
            for y in range(sheet.height):
                for x in range(sheet.width):
                    histogram[sheet.pixels[x, y][3]] += 1
            if sheet.width > 256 or sheet.height > 144 or not histogram[255] or histogram[0] + histogram[255] != sheet.width * sheet.height:
                raise ValueError(f'{sheet.path}: expected a hard-edged silhouette within the battle viewport')
            check_authored_frame(identity, enemies[identity], sheet, location)
        yield identity, enemies[identity], entry['file'], sheet.preview()


def compile_enemy_art(source, art):
    folder = source / 'graphics' / 'enemies'
    entries = manifest(folder, 'enemy image', 'enemies', 2)['enemies']
    sprites = Sprites('assets/battle/enemy_sprites')
    images = Images(source)
    for identity, enemy in art['enemies'].items():
        entry = entries.get(identity)
        if entry is None:
            raise ValueError(f'{folder / "manifest.json"}: enemy {identity} has no image')
        location = f'{folder / "manifest.json"}: enemy {identity}'
        sheet = images.sheet(folder, entry.get('file'), location)
        if sheet.mode == 'RGBA':
            # True-colour frames use the shared tint in the renderer.
            if 'x' in entry or 'y' in entry:
                raise ValueError(f'{location}: an authored picture has no sprite anchor')
            check_authored_frame(identity, enemy, sheet, location)
            def sample(x, y, sheet=sheet):
                return sheet.pixels[x, y], UNBOUND

            parts = [sprites.image(sheet.width, sheet.height, sample,
                                   x=(enemy['width'] - sheet.width) // 2, y=enemy['height'] - sheet.height)]
            if 'display_height' in entry:
                height = entry['display_height']
                if type(height) is not int or not 1 <= height <= sheet.height:
                    raise ValueError(f'{location}: invalid display_height')
                parts[0]['display_height'] = height
            enemy['authored'] = True
        else:
            parts = images.frame(sprites, folder, entry, location)
        sprites.frames[identity] = {'parts': parts}
        enemy['sprite'] = sprites.prefix + '.json'
    return sprites.finish()


def background_entries(folder, art):
    def identities(table, location):
        if not isinstance(table, dict):
            raise ValueError(f'{location}: expected an object keyed by encounter ID')
        for key in table:
            if (not isinstance(key, str) or not 1 <= len(key) <= 5 or not key.isascii()
                    or not key.isdecimal() or str(int(key)) != key or int(key) > 65535):
                raise ValueError(f'{location}: invalid background ID {key!r}')
        return set(table)

    location = folder / 'manifest.json'
    kinds = identities(art['backgrounds'], 'battle_art.json/backgrounds')
    entries = manifest(folder, 'battle background', 'backgrounds', 2)['backgrounds']
    difference = identities(entries, location) ^ kinds
    if difference:
        raise ValueError(f'{location}: backgrounds {sorted(difference, key=int)[:8]} differ from the battle art table')
    return entries


def compile_battle_effect_art(source, art):
    images = Images(source)
    groups, layers = required_groups(art)

    folder = source / 'graphics' / 'battle_effects'
    entries = manifest(folder, 'battle effect', 'groups', 2)['groups']
    if set(entries) != set(groups):
        raise ValueError(f'{folder / "manifest.json"}: groups {sorted(set(entries) ^ set(groups))[:8]} differ from the battle art table')
    sprites = Sprites('assets/battle/effect_sprites')
    for group, frames in entries.items():
        if set(frames) != {str(frame) for frame in groups[group]}:
            raise ValueError(f'{folder / "manifest.json"}: {group} frames differ from the battle art table')
        for frame, entry in sorted(frames.items(), key=lambda item: int(item[0])):
            location = f'{folder / "manifest.json"}: {group}/{frame}'
            # Popup digits are presentation frames like the popup window and the status icons.
            key = f'presentation/digit_{frame}' if group == 'presentation_digits' else f'{group}/{frame}'
            sprites.frames[key] = {'parts': images.frame(sprites, folder, entry, location)}
    art['effect_sprites'] = sprites.prefix + '.json'
    output = sprites.finish()

    folder = source / 'graphics' / 'battle_backgrounds'
    entries = background_entries(folder, art)
    sprites = Sprites('assets/battle/backgrounds')
    for kind in sorted(entries, key=int):
        location = f'{folder / "manifest.json"}: background {kind}'
        image = images.layer(sprites, folder, entries[kind], location)
        if image['size'] != [256, 144]:
            raise ValueError(f'{location}: expected a 256x144 image')
        sprites.frames[kind] = image
    art['background_sprites'] = sprites.prefix + '.json'
    output.update(sprites.finish())

    folder = source / 'graphics' / 'battle_foregrounds'
    entries = manifest(folder, 'battle foreground', 'layers', 2)['layers']
    if set(entries) != layers:
        raise ValueError(f'{folder / "manifest.json"}: layers {sorted(set(entries) ^ layers)[:8]} differ from the battle art table')
    sprites = Sprites('assets/battle/foregrounds')
    for key, entry in entries.items():
        location = f'{folder / "manifest.json"}: {key}'
        x, y = entry.get('x', 0), entry.get('y', 0)
        if type(x) is not int or type(y) is not int:
            raise ValueError(f'{location}: the image anchor must be an [x, y] pair')
        # Inspection glyphs, sky rows and the solid fills are addressed pixel by pixel inside the image.
        name = key.rsplit('/', 1)[1]
        sprites.frames[key] = images.layer(sprites, folder, entry, location, x, y,
                                           crop=not (name == 'solid' or name.startswith('row_') or name in INSPECTION))
    art['foreground_sprites'] = sprites.prefix + '.json'
    output.update(sprites.finish())
    return output


def validate_battle_art(source, art):
    """Check every image the battle can request against the manifests, without compiling pixels."""
    validate_restore_tables(art)
    for _ in enemy_images(source, art['enemies']):
        pass
    images = Images(source)
    groups, layers = required_groups(art)
    folder = source / 'graphics' / 'battle_effects'
    entries = manifest(folder, 'battle effect', 'groups', 2)['groups']
    if set(entries) != set(groups):
        raise ValueError(f'{folder / "manifest.json"}: groups {sorted(set(entries) ^ set(groups))[:8]} differ from the battle art table')
    for group, frames in entries.items():
        if set(frames) != {str(frame) for frame in groups[group]}:
            raise ValueError(f'{folder / "manifest.json"}: {group} frames differ from the battle art table')
        for frame, entry in frames.items():
            location = f'{folder / "manifest.json"}: {group}/{frame}'
            images.frame(Probe(), folder, entry, location)
    folder = source / 'graphics' / 'battle_backgrounds'
    entries = background_entries(folder, art)
    for kind, entry in entries.items():
        sheet = images.indexed(folder, entry.get('file'), f'{folder / "manifest.json"}: background {kind}')
        if (sheet.width, sheet.height) != (256, 144):
            raise ValueError(f'{sheet.path}: expected a 256x144 image')
    folder = source / 'graphics' / 'battle_foregrounds'
    entries = manifest(folder, 'battle foreground', 'layers', 2)['layers']
    if set(entries) != layers:
        raise ValueError(f'{folder / "manifest.json"}: layers {sorted(set(entries) ^ layers)[:8]} differ from the battle art table')
    for key, entry in entries.items():
        location = f'{folder / "manifest.json"}: {key}'
        x, y = entry.get('x', 0), entry.get('y', 0)
        if type(x) is not int or type(y) is not int:
            raise ValueError(f'{location}: the image anchor must be an [x, y] pair')
        images.indexed(folder, entry.get('file'), location)


if __name__ == '__main__':
    try:
        root = Path(sys.argv[1]).resolve()
        validate_battle_art(root, read_json(root / 'documents/json/battle_art.json'))
    except (OSError, ValueError, KeyError, TypeError) as error:
        sys.exit(f'{error}\n')
    print('battle art manifests match the battle art table')
