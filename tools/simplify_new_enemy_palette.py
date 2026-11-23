#!/usr/bin/env python3
"""Simplify palette of the 4 approved new-enemy concept images.

Pure local image processing (Pillow only, no AI / no generation):
  1. cut out the flat grey/black studio background -> transparency
  2. merge nearby colors into a small palette (16 / 10 colors)
     so each body part reads as one or two flat color blocks like the original
     battle sprites, while keeping the exact same artwork/shape.
"""
import os
from PIL import Image, ImageDraw, ImageFont

BASE = r"C:\Users\qianz\.workbuddy\clipboard-images"
OUT = r"D:\code\dream_tun3\analysis\new-enemy-concepts"
os.makedirs(OUT, exist_ok=True)

ITEMS = [
    ("彪将", "clipboard-2026-11-22T13-56-07-151Z-11fe481e.jpg", "grey"),
    ("郭汜", "clipboard-2026-11-22T13-56-07-154Z-c914b542.jpg", "grey"),
    ("吕虔", "clipboard-2026-11-22T13-56-07-157Z-47e00b36.jpg", "black"),
    ("袁术", "clipboard-2026-11-22T13-56-07-161Z-d4fdb6d7.jpg", "grey"),
]
MARK = (255, 0, 255)


def cutout(im: Image.Image, bg: str):
    im = im.convert("RGB")
    w, h = im.size
    thresh = 12 if bg == "black" else 20
    seeds = [(0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1),
             (w // 2, 0), (w // 2, h - 1), (0, h // 2), (w - 1, h // 2),
             (w // 4, 0), (3 * w // 4, 0), (w // 4, h - 1), (3 * w // 4, h - 1)]
    for s in seeds:
        if im.getpixel(s) == MARK:
            continue
        ImageDraw.floodfill(im, s, MARK, thresh=thresh)
    px = im.load()
    mask = Image.new("L", (w, h), 0)
    mp = mask.load()
    # pick a foreground color to overwrite MARK pixels before quantization
    fg_fill = None
    for y in range(h):
        for x in range(w):
            if px[x, y] != MARK:
                fg_fill = px[x, y]
                break
        if fg_fill:
            break
    fg_fill = fg_fill or (40, 40, 40)
    cleaned = Image.new("RGB", (w, h), fg_fill)
    cp = cleaned.load()
    for y in range(h):
        for x in range(w):
            c = px[x, y]
            if c == MARK:
                mp[x, y] = 0
            else:
                cp[x, y] = c
                mp[x, y] = 255
    return cleaned, mask


def quantize_to(src: Image.Image, mask: Image.Image, n: int) -> Image.Image:
    q = src.quantize(colors=n, method=Image.MEDIANCUT).convert("RGB")
    out = Image.new("RGBA", src.size, (0, 0, 0, 0))
    out.paste(q, (0, 0), mask)
    return out


def thumb(im, box):
    im = im.copy()
    im.thumbnail(box, Image.LANCZOS)
    return im


def main():
    results = {}
    for name, f, bg in ITEMS:
        src = Image.open(os.path.join(BASE, f)).convert("RGB")
        cleaned, mask = cutout(src, bg)
        transparent = Image.new("RGBA", src.size, (0, 0, 0, 0))
        transparent.paste(cleaned, (0, 0), mask)
        transparent.save(os.path.join(OUT, f"{name}-原图透明.png"))
        q16 = quantize_to(cleaned, mask, 16)
        q10 = quantize_to(cleaned, mask, 10)
        q16.save(os.path.join(OUT, f"{name}-16色.png"))
        q10.save(os.path.join(OUT, f"{name}-10色.png"))
        results[name] = (transparent, q16, q10)
        ncol16 = len(q16.convert("RGB").getcolors(q16.width * q16.height) or [])
        ncol10 = len(q10.convert("RGB").getcolors(q10.width * q10.height) or [])
        print(f"{name}: 抠图alpha={mask.histogram()[255]}  16档实际色数~{ncol16}  10档实际色数~{ncol10}")

    # contact sheet: rows = characters, cols = original-transparent | 16色 | 10色
    cw, ch = 360, 400
    names = ["原图(仅抠背景)", "16 色", "10 色"]
    sheet = Image.new("RGB", (3 * cw, len(ITEMS) * ch + 46), (238, 238, 242))
    dr = ImageDraw.Draw(sheet)
    try:
        ft = ImageFont.truetype(r"C:\Windows\Fonts\msyh.ttc", 19)
        fh = ImageFont.truetype(r"C:\Windows\Fonts\msyh.ttc", 15)
    except Exception:
        ft = fh = ImageFont.load_default()
    dr.text((12, 12), "新增形象 · 配色简化对比（形象不变，仅合并相近色）", fill=(30, 30, 36), font=ft)
    for r, (name, _, _) in enumerate(ITEMS):
        y0 = 46 + r * ch
        dr.text((8, y0 + 4), name, fill=(180, 40, 40), font=fh)
        for c, im in enumerate(results[name]):
            t = thumb(im, (cw - 20, ch - 46))
            x = c * cw + (cw - t.width) // 2
            y = y0 + 34 + (ch - 46 - t.height) // 2
            # checkerboard behind transparency
            cell = 12
            for by in range(y, y + t.height, cell):
                for bx in range(x, x + t.width, cell):
                    shade = 224 if ((bx - x) // cell + (by - y) // cell) % 2 == 0 else 205
                    dr.rectangle([bx, by, min(bx + cell, x + t.width), min(by + cell, y + t.height)],
                                 fill=(shade, shade, shade))
            sheet.paste(t, (x, y), t)
            dr.text((c * cw + 8, y0 + ch - 24), names[c], fill=(60, 60, 70), font=fh)
    p = os.path.join(OUT, "配色对比.png")
    sheet.save(p)
    print("wrote", p, sheet.size)


if __name__ == "__main__":
    main()
