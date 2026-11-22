"""Compile authored enemy images with the battle's existing sprite format."""
from PIL import Image

from character_runtime import Sprites, UNBOUND, rgb
from resource_pipeline import read_json, safe


def enemy_images(source, enemies):
    folder = source / 'graphics' / 'enemies'
    manifest = folder / 'manifest.json'
    if not manifest.is_file():
        return
    document = read_json(manifest)
    if document['schema'] != 1 or not isinstance(document['sprites'], dict):
        raise ValueError(f'{manifest}: expected an enemy sprite manifest')
    for identity, filename in document['sprites'].items():
        enemy = enemies.get(identity)
        if not enemy or len(enemy['idle']['frames']) != 1 or 'tiles' not in enemy:
            raise ValueError(f'{manifest}: enemy {identity} has no battle artwork')
        path = safe(folder, filename)
        with Image.open(path) as loaded:
            if loaded.format != 'PNG' or loaded.mode != 'RGBA':
                raise ValueError(f'{path}: expected RGBA PNG')
            image = loaded.copy()
        alpha = image.getchannel('A')
        histogram = alpha.histogram()
        if (image.width > 256 or image.height > 144 or not histogram[255] or
                histogram[0] + histogram[255] != image.width * image.height):
            raise ValueError(f'{path}: expected a hard-edged silhouette within the battle viewport')
        yield identity, enemy, image


def compile_enemy_art(source, art):
    sprites = Sprites('assets/battle/enemy_sprites')
    for identity, enemy, image in enemy_images(source, art['enemies']):
        offset = enemy['palette_offset']
        words = [0] * 16
        words[:len(art['enemy_palette'])] = art['enemy_palette']
        words[offset:offset + len(enemy['palette'])] = enemy['palette']
        palette = [rgb(word) for word in words]
        pixels = image.load()

        def sample(x, y):
            rgba = pixels[x, y]
            # Static RGB is used normally. Explicit palette roles serve skill tints.
            index = min(range(1, 16), key=lambda n: sum(
                (rgba[c] - palette[n][c]) ** 2 for c in range(3)))
            return rgba, UNBOUND | (index << 10)

        # Use enemy IDs so other enemies that shared the original frame stay independent.
        idle = enemy['idle']['frames'][0]
        cost = len(art['frames'][str(idle[0])]['parts'])
        part = sprites.image(
            image.width, image.height, sample, wrap=True, cost=cost,
            x=(enemy['width'] - image.width) // 2,
            y=enemy['height'] - image.height,
        )
        sprites.frames[identity] = {'parts': [part]}
        idle[0] = int(identity)
        enemy['sprite'] = sprites.prefix + '.json'
        del enemy['tiles'], enemy['tile_base']
    return sprites.finish() if sprites.frames else {}
