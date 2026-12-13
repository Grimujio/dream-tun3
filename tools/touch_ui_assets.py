#!/usr/bin/env python3
"""Check the Android touch UI art and cut the APK icon out of its opaque source.

The six button textures and the icon source live in editable_assets/android.
The buttons are authored art and are never rewritten here: the loader crops
them to the visible disc, lifts a partly transparent disc to full opacity and
limits the texture side, and the Android packaging stages a downscaled copy.
This tool verifies those inputs and cuts the icon into a transparent square
plus the Android mipmap set.
"""
from __future__ import annotations

import argparse
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'editable_assets' / 'android'
RES = ROOT / 'android' / 'app' / 'src' / 'main' / 'res'

# The runtime reads exactly these names, on Android from the APK assets and on
# the desktop debug switch from the source directory.
BUTTONS = ('a.png', 'b.png', 'c.png', 'n.png', 'stick_base.png', 'stick_knob.png')
ICON_SOURCE = 'icon.jpeg'
ICON_OUTPUT = 'icon.png'
# Anything below this alpha is background noise, not visible art.
ALPHA_FLOOR = 16
# The icon source is an opaque render on white: flood fill the white backdrop
# from the border and soften the blend band around the frame.
ICON_FLOOD_TOLERANCE = 40
ICON_EDGE_RAMP = 175
ICON_MARGIN = 0.06
MIPMAPS = {'mdpi': 48, 'hdpi': 72, 'xhdpi': 96, 'xxhdpi': 144, 'xxxhdpi': 192}


def visible_box(alpha: Image.Image) -> tuple[int, int, int, int] | None:
    return alpha.point(lambda value: 255 if value >= ALPHA_FLOOR else 0).getbbox()


def cut_icon(source: Path) -> Image.Image:
    image = Image.open(source).convert('RGB')
    width, height = image.size
    marker = (255, 0, 255)
    flood = image.copy()
    seeds = ([(x, 0) for x in range(0, width, 8)] + [(x, height - 1) for x in range(0, width, 8)]
             + [(0, y) for y in range(0, height, 8)] + [(width - 1, y) for y in range(0, height, 8)])
    for seed in seeds:
        if flood.getpixel(seed) != marker:
            ImageDraw.floodfill(flood, seed, marker, thresh=ICON_FLOOD_TOLERANCE)
    difference = ImageChops.difference(flood, Image.new('RGB', flood.size, marker))
    red, green, blue = difference.split()
    backdrop = ImageChops.lighter(ImageChops.lighter(red, green), blue).point(
        lambda value: 255 if value == 0 else 0)
    alpha = Image.new('L', image.size, 255)
    alpha.paste(0, mask=backdrop)
    # The frame edge is a blend of frame and white: fade it instead of leaving
    # a white outline behind.
    band = backdrop.filter(ImageFilter.MaxFilter(5))
    ramp = image.convert('RGB').split()
    darkest = ImageChops.darker(ImageChops.darker(ramp[0], ramp[1]), ramp[2])
    soft = darkest.point([max(0, min(255, round(255 * (255 - value) / ICON_EDGE_RAMP)))
                          for value in range(256)])
    alpha.paste(ImageChops.darker(alpha, soft), mask=band)
    icon = image.convert('RGBA')
    icon.putalpha(alpha)
    box = visible_box(alpha)
    if box is None:
        raise ValueError(f'{source}: the icon has no visible pixel')
    icon = icon.crop(box)
    side = max(icon.size)
    square = Image.new('RGBA', (side, side), (0, 0, 0, 0))
    square.paste(icon, ((side - icon.width) // 2, (side - icon.height) // 2))
    margin = round(side * ICON_MARGIN)
    framed = Image.new('RGBA', (side + 2 * margin, side + 2 * margin), (0, 0, 0, 0))
    framed.paste(square, (margin, margin))
    return framed


def export_icon(source: Path, output: Path, res: Path) -> list[str]:
    icon = cut_icon(source)
    icon.save(output, 'PNG', optimize=True)
    written = [f'{output.name}: {icon.size}']
    for density, side in MIPMAPS.items():
        directory = res / f'mipmap-{density}'
        directory.mkdir(parents=True, exist_ok=True)
        target = directory / 'ic_launcher.png'
        icon.resize((side, side), Image.LANCZOS).save(target, 'PNG', optimize=True)
        written.append(f'{target.relative_to(ROOT).as_posix()}: {side}x{side}')
    return written


def check(source: Path) -> list[str]:
    report = []
    for name in BUTTONS:
        path = source / name
        image = Image.open(path)
        if image.mode != 'RGBA':
            raise ValueError(f'{path}: expected an RGBA PNG, found {image.mode}')
        alpha = image.getchannel('A')
        if max(alpha.getpixel((0, 0)), alpha.getpixel((image.width - 1, image.height - 1))) >= ALPHA_FLOOR:
            raise ValueError(f'{path}: the corners are not transparent')
        box = visible_box(alpha)
        if box is None:
            raise ValueError(f'{path}: the texture has no visible pixel')
        if box[2] - box[0] < image.width * 0.5 or box[3] - box[1] < image.height * 0.5:
            raise ValueError(f'{path}: the visible disc is unexpectedly small')
        report.append(f'{name}: {image.size} ok')
    icon_path = source / ICON_OUTPUT
    icon = Image.open(icon_path)
    if icon.mode != 'RGBA' or icon.getchannel('A').getpixel((0, 0)) >= ALPHA_FLOOR:
        raise ValueError(f'{icon_path}: expected a transparent RGBA icon')
    report.append(f'{ICON_OUTPUT}: {icon.size} ok')
    return report


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=['check', 'icon'])
    parser.add_argument('--source', type=Path, default=SOURCE)
    parser.add_argument('--res', type=Path, default=RES)
    arguments = parser.parse_args()
    source = arguments.source.resolve()
    if arguments.command == 'check':
        for line in check(source):
            print(line)
        return
    for line in export_icon(source / ICON_SOURCE, source / ICON_OUTPUT, arguments.res.resolve()):
        print(line)


if __name__ == '__main__':
    main()
