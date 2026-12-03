"""Build a gallery or compare reused battle art from the editable resource tree."""
import argparse
from collections import defaultdict
import os
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

from battle_art import enemy_images
from glyph_text import glyph_cells
from resource_pipeline import ROOT, read_json


class EnemyGallery:
    def __init__(self, source):
        documents = source / "documents" / "json"
        self.art = read_json(documents / "original_battle_art.json")
        battle_ui = read_json(documents / "original_interface.json")["battle"]
        name_cells = glyph_cells(battle_ui["enemy_names"], {}, 'original_interface.json/battle/enemy_names')
        enemies_doc = read_json(source / "enemies" / "enemies.json")
        self.experience = {row["id"]: row["xp_reward"] for row in enemies_doc["enemies"]}
        self.bosses = {row["id"] for row in enemies_doc["enemies"] if "first_win" in row}
        self.enemies = {int(key): value for key, value in self.art["enemies"].items()}
        self.images = {}
        self.filenames = {}
        for identity, _, filename, image in enemy_images(source, self.art["enemies"]):
            eid = int(identity)
            self.images[eid] = image
            self.filenames[eid] = filename
        self.names = {}
        for identity in self.enemies:
            cells = name_cells[identity * 3:identity * 3 + 3]
            self.names[identity] = "".join(chr(cell - 0x10000) for cell in cells if cell).strip()

    def render(self, identity, scale=1):
        image = self.images.get(identity)
        if image is None:
            return None
        if scale != 1:
            return image.resize((image.width * scale, image.height * scale), Image.Resampling.NEAREST)
        return image

    def reuse_groups(self):
        groups = defaultdict(list)
        for identity in sorted(self.enemies):
            filename = self.filenames.get(identity)
            if filename is not None:
                groups[filename].append(identity)
        return [(filename, ids) for filename, ids in groups.items() if len(ids) > 1 and self.bosses.intersection(ids)]

    def caption(self, identity):
        suffix = " *" if identity in self.bosses else ""
        return f"#{identity:03d} {self.names[identity]}{suffix}"


def draw_sheet(gallery, rows, title, path, font_file, scale):
    width, height, header = 340, 310, 38
    columns = max(len(row) for row in rows)
    sheet = Image.new("RGB", (columns * width, header + len(rows) * height), "#f5f5f7")
    draw = ImageDraw.Draw(sheet)
    font = ImageFont.truetype(str(font_file), 16) if font_file else ImageFont.load_default(size=16)
    draw.text((12, 10), title, fill="#202028", font=font)
    for row, identities in enumerate(rows):
        for column, identity in enumerate(identities):
            x, y = column * width, header + row * height
            draw.rectangle((x + 2, y + 2, x + width - 3, y + height - 3), outline="#ced0d7")
            art = gallery.render(identity, scale)
            if art is not None:
                left = x + (width - art.width) // 2
                top = y + (height - 42 - art.height) // 2
                sheet.paste(art, (left, top), art)
            draw.text((x + 8, y + height - 37), gallery.caption(identity), fill="#202028", font=font)
            draw.text((x + 8, y + height - 20), f"EXP {gallery.experience[identity]}", fill="#575764", font=font)
    sheet.save(path)


def export_gallery(gallery, output, font):
    identities = sorted(gallery.enemies)
    for identity in identities:
        art = gallery.render(identity, 2)
        if art is not None:
            art.save(output / f"enemy-{identity:03d}.png")
    for first in range(0, len(identities), 30):
        page = identities[first:first + 30]
        rows = [page[index:index + 5] for index in range(0, len(page), 5)]
        draw_sheet(gallery, rows, f"Enemy gallery {page[0]:03d}-{page[-1]:03d}",
                   output / f"gallery-{first // 30 + 1}.png", font, 2)


def export_duplicates(gallery, output, font):
    groups = gallery.reuse_groups()
    lines = ["# 首胜 BOSS 共用的战斗图像", "", "* 表示首胜 BOSS。", "",
             "| 图片 | 敌人 |", "|---|---|"]
    for filename, identities in groups:
        captions = " / ".join(gallery.caption(identity) for identity in identities)
        lines.append(f"| {filename} | {captions} |")
    (output / "duplicate-bosses.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    if groups:
        draw_sheet(gallery, [identities for _, identities in groups], "Shared boss artwork",
                   output / "duplicate-bosses.png", font, 1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("gallery", "duplicates"))
    parser.add_argument("--source", type=Path, default=ROOT / "editable_assets")
    parser.add_argument("--output", type=Path, required=True)
    windows_font = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts" / "msyh.ttc"
    parser.add_argument("--font", type=Path, default=windows_font if windows_font.is_file() else None)
    args = parser.parse_args()
    try:
        gallery = EnemyGallery(args.source.resolve())
        args.output.mkdir(parents=True, exist_ok=True)
        export = export_gallery if args.mode == "gallery" else export_duplicates
        export(gallery, args.output, args.font)
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
