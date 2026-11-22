#!/usr/bin/env python3
"""Render all original battle enemies from editable_assets data.

Faithfully reproduces the C++ OriginalBattleView sprite pipeline in
src/render/battle_view.cpp:
  - atlas tile sample: byte = data[tile*32 + y*4 + x//2]; hi nibble if x even
  - part tile index  : (attr & 2047) + (sx//8)*(height//8) + sy//8
  - flip             : attr&0x800 -> horizontal, attr&0x1000 -> vertical
  - palette bank     : (attr>>13)&3, enemy sprites use bank 2 -> palette[32+color]
  - enemy palette    : palette[32:42] = enemy_palette, then overridden by
                       enemy.palette at 32+palette_offset
  - rgb              : 3-bit channel v -> (v<<5)|(v<<2)|(v>>1), B/G/R from c bits

No image generation is used; every pixel comes from the shipped ROM-derived
bank PNGs and JSON definitions.
"""
import json, os, re, sys
from PIL import Image, ImageDraw, ImageFont

ROOT = r"D:\code\dream_tun3"
ART = os.path.join(ROOT, "editable_assets", "documents", "json", "original_battle_art.json")
GFX = os.path.join(ROOT, "editable_assets", "graphics", "battle")
MD = os.path.join(ROOT, "analysis", "battle-data-reference.md")
OUT = os.path.join(ROOT, "analysis", "enemy-gallery")

d = json.load(open(ART, encoding="utf-8"))
banks = d["banks"]
enemies = d["enemies"]
frames = d["frames"]
enemy_palette = d["enemy_palette"]

# ---- final names + exp from battle-data-reference.md (user-confirmed) ----
names, exp, bosses = {}, {}, {}
for line in open(MD, encoding="utf-8"):
    m = re.match(r"\|\s*(\d+)\s*\|\s*([^|]+?)\s*\|", line)
    if not m:
        continue
    i = int(m.group(1))
    if i in (1,) and "黄巾贼" not in m.group(2):
        continue
    cols = [c.strip() for c in line.strip().strip("|").split("|")]
    if len(cols) < 10 or not cols[0].isdigit():
        continue
    names[i] = cols[1]
    try:
        exp[i] = int(cols[8])
    except ValueError:
        pass
    bosses[i] = "★" in cols[10] if len(cols) > 10 else False

# ---- bank cache: bytes per 8x8 tile (4bpp) ----
_bank_cache = {}
def bank_bytes(key):
    if key in _bank_cache:
        return _bank_cache[key]
    b = banks[key]
    p = os.path.join(GFX, key + ".png")
    im = Image.open(p).convert("P")
    w, h = im.size
    assert w % 8 == 0 and h % 8 == 0, (key, im.size)
    px = im.load()
    data = bytearray()
    for ty in range(h // 8):
        for tx in range(w // 8):
            # pack 8x8 into 32 bytes, row-major, hi nibble at even x
            row = bytearray(32)
            for y in range(8):
                for x in range(8):
                    v = px[tx * 8 + x, ty * 8 + y] & 15
                    if x & 1:
                        row[y * 4 + x // 2] |= v
                    else:
                        row[y * 4 + x // 2] |= v << 4
            data += row
    _bank_cache[key] = bytes(data)
    return _bank_cache[key]

def sample(data, tile, x, y):
    if x < 0 or x > 7 or y < 0 or y > 7:
        return 0
    byte = data[tile * 32 + y * 4 + x // 2]
    return (byte & 15) if (x & 1) else (byte >> 4)

def expand(v):
    return (v << 5) | (v << 2) | (v >> 1)

def rgb(c):
    r = expand((c >> 1) & 7)
    g = expand((c >> 5) & 7)
    b = expand((c >> 9) & 7)
    return (r, g, b)

def palette_for(entry):
    pal = [0] * 64
    for i in range(16):
        # party_palette not needed for enemy rendering (bank 2 only), keep 0
        pass
    for i in range(10):
        pal[32 + i] = enemy_palette[i]
    off = entry["palette_offset"]
    for j, c in enumerate(entry["palette"]):
        pal[32 + off + j] = c
    return pal

# Some enemies have no own tiles/palette; they reuse the bank of another
# enemy sharing the same idle frame (verified from original_battle_art.json).
_frame_source = {}
for _k, _v in enemies.items():
    if "tiles" not in _v:
        continue
    _fid = _v.get("idle", {}).get("frames", [[None]])[0][0]
    _frame_source.setdefault(_fid, _v)

def render_enemy(eid, scale=1):
    entry = enemies[str(eid)]
    clip = entry["idle"]
    fclip = clip["frames"]
    fid = fclip[0][0] if fclip else None
    if fid is None or str(fid) not in frames:
        return None
    frame = frames[str(fid)]
    W, H = entry["width"], entry["height"]
    src = entry if "tiles" in entry else _frame_source.get(fid)
    if src is None:
        return None
    data = bank_bytes(src["tiles"])
    tile_base = src["tile_base"]
    pal = palette_for(src)
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    pix = img.load()
    for part in frame["parts"]:
        attr = part["attribute"]
        pw, ph = part["width"], part["height"]
        px, py = part["x"], part["y"]
        flip_h = bool(attr & 0x800)
        flip_v = bool(attr & 0x1000)
        bank = (attr >> 13) & 3
        base_tile = attr & 2047
        for yy in range(ph):
            for xx in range(pw):
                sx = pw - 1 - xx if flip_h else xx
                sy = ph - 1 - yy if flip_v else yy
                tile = base_tile + (sx // 8) * (ph // 8) + sy // 8
                color = sample(data, tile - tile_base, sx & 7, sy & 7)
                if not color:
                    continue
                idx = bank * 16 + color
                cval = pal[idx] if idx < len(pal) else 0
                r, g, b = rgb(cval)
                tx, ty = px + xx, py + yy
                if 0 <= tx < W and 0 <= ty < H:
                    pix[tx, ty] = (r, g, b, 255)
    if scale > 1:
        img = img.resize((W * scale, H * scale), Image.NEAREST)
    return img

def draw_grid(ids, cols, cellw, cellh, title, path, scale):
    rows = (len(ids) + cols - 1) // cols
    header = 46
    sheet = Image.new("RGB", (cols * cellw, header + rows * cellh), (245, 245, 247))
    dr = ImageDraw.Draw(sheet)
    try:
        font = ImageFont.truetype(r"C:\Windows\Fonts\msyh.ttc", 15)
        fsm = ImageFont.truetype(r"C:\Windows\Fonts\msyh.ttc", 12)
        ft = ImageFont.truetype(r"C:\Windows\Fonts\msyh.ttc", 20)
    except Exception:
        font = fsm = ft = ImageFont.load_default()
    dr.text((12, 10), title, fill=(28, 28, 34), font=ft)
    for n, eid in enumerate(ids):
        r, c = divmod(n, cols)
        x0, y0 = c * cellw, header + r * cellh
        dr.rectangle([x0 + 2, y0 + 2, x0 + cellw - 3, y0 + cellh - 3],
                     outline=(205, 205, 212), width=1)
        im = render_enemy(eid, scale=scale)
        if im is None:
            dr.text((x0 + 8, y0 + 8), f"#{eid} no-frame", fill=(180, 60, 60), font=fsm)
            continue
        # sprite area = whole cell minus a fixed bottom label band
        label_h = 46
        area_h = cellh - label_h
        ax = x0 + (cellw - im.width) // 2
        ay = y0 + (area_h - im.height) // 2
        sheet.paste(im, (ax, ay), im)
        nm = names.get(eid, "?")
        ex = exp.get(eid, "?")
        star = " ★" if bosses.get(eid) else ""
        dr.rectangle([x0 + 2, y0 + area_h, x0 + cellw - 3, y0 + cellh - 3],
                     fill=(238, 238, 242))
        dr.text((x0 + 8, y0 + area_h + 3), f"#{eid:03d}  {nm}{star}",
                fill=(24, 24, 30), font=font)
        dr.text((x0 + 8, y0 + area_h + 24), f"EXP {ex}", fill=(110, 110, 120), font=fsm)
    sheet.save(path)
    print("wrote", path, sheet.size)

def main():
    os.makedirs(OUT, exist_ok=True)
    ids = sorted(int(k) for k in enemies)
    # single sprites first (2x for readability)
    for eid in ids:
        im = render_enemy(eid, scale=2)
        if im:
            im.save(os.path.join(OUT, f"enemy-{eid:03d}-{names.get(eid,'?')}.png"))
    # overview pages: 5 cols x 6 rows = 30 per page, big cells fit 320x256 sprites
    per = 30
    pages = (len(ids) + per - 1) // per
    for p in range(pages):
        chunk = ids[p * per:(p + 1) * per]
        draw_grid(chunk, 5, 340, 320,
                  f"吞食天地III 全怪物图鉴  {p+1}/{pages}  (ID {min(chunk)}-{max(chunk)})",
                  os.path.join(OUT, f"gallery-{p+1}.png"), scale=2)
    print("total enemies", len(ids), "pages", pages)

if __name__ == "__main__":
    main()
