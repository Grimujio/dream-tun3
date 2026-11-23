#!/usr/bin/env python3
"""只改指定角色【盔甲】的配色，人物脸/皮肤/武器/布料一律不动。

彪将：绿色甲片 + 黄白格子高光 -> 统一成绿色（保留黑勾线、金色描边）
郭汜：灰色甲片（深浅灰格子）   -> 统一成银灰色（保留黑勾线、金描边、紫布料）

做法：从甲片主色种子膨胀出空间 mask，只在 mask 内把非保留色替换为统一主色。
纯本地 numpy/Pillow 处理，不调用任何生成。
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, r"tools")
from simplify_new_enemy_palette import cutout, BASE, OUT

MARK = (255, 0, 255)


def dilate(mask: np.ndarray, n: int) -> np.ndarray:
    """二值 mask 膨胀 n 像素（4 邻域）。"""
    m = mask.copy()
    for _ in range(n):
        d = m.copy()
        d[1:, :] |= m[:-1, :]
        d[:-1, :] |= m[1:, :]
        d[:, 1:] |= m[:, :-1]
        d[:, :-1] |= m[:, 1:]
        m = d
    return m


def erode(mask: np.ndarray, n: int) -> np.ndarray:
    return ~dilate(~mask, n)


def close_mask(mask: np.ndarray, n: int) -> np.ndarray:
    """闭运算：填平甲片内部被黑线分隔出的小空隙，连成实心块。"""
    return erode(dilate(mask, n), n)


def keep_large(mask: np.ndarray, min_px: int) -> np.ndarray:
    """只保留面积 >= min_px 的连通块（甲片），滤掉腰带扣等小件。"""
    from collections import deque
    h, w = mask.shape
    seen = np.zeros_like(mask, dtype=bool)
    out = np.zeros_like(mask, dtype=bool)
    ys, xs = np.where(mask)
    for sy, sx in zip(ys, xs):
        if seen[sy, sx]:
            continue
        q = deque([(sy, sx)])
        seen[sy, sx] = True
        pts = []
        while q:
            y, x = q.popleft()
            pts.append((y, x))
            for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                ny, nx = y + dy, x + dx
                if 0 <= ny < h and 0 <= nx < w and mask[ny, nx] and not seen[ny, nx]:
                    seen[ny, nx] = True
                    q.append((ny, nx))
        if len(pts) >= min_px:
            for y, x in pts:
                out[y, x] = True
    return out


def recolor(name, fname, bg, seed_fn, target, keep_fn, dil_n, solid=False, ellipses=None):
    im = Image.open(os.path.join(BASE, fname)).convert("RGB")
    cleaned, pilmask = cutout(im, bg)
    arr = np.array(cleaned).astype(np.int16)
    fg = np.array(pilmask) == 255
    r, g, b = arr[:, :, 0], arr[:, :, 1], arr[:, :, 2]
    h, w = fg.shape

    seed = fg & seed_fn(r, g, b)
    if solid == 3:
        # 手工框定的甲片椭圆区域；区域内除蓝色布料/近黑外全部填绿 -> 纯绿无格子
        m = np.zeros((h, w), dtype=bool)
        yy, xx = np.ogrid[:h, :w]
        for cx, cy, rx, ry in ellipses:
            m |= (((xx - cx) / rx) ** 2 + ((yy - cy) / ry) ** 2) <= 1.0
        # 椭圆内排除蓝色布料和黑色轮廓线（保留甲片形状），黄格子/淡黄高光并成绿
        nonblue = (b <= r + 18) & (b <= g + 18) & (r + g + b > 105)
        armor = m & fg & nonblue
    elif solid == 2:
        # 闭运算把每片甲连成实心（填平被黑线围住的黄格子），向内缩保留外圈金边，
        # 区域内（绿底+黄格子+黑勾线）全部填绿 -> 纯绿甲片、无格子。
        solid_armor = keep_large(close_mask(seed, dil_n), 300)
        armor = erode(solid_armor, 2) & fg
    elif solid == 1:
        armor = dilate(close_mask(seed, dil_n), 4) & fg
    else:
        armor = dilate(seed, dil_n) & fg          # 甲片空间 mask
    keep = keep_fn(r, g, b)                    # 黑线/金描边/布料等保留
    change = armor & ~keep
    arr[change] = np.array(target, dtype=np.int16)

    changed = int(change.sum())
    total_armor = int(armor.sum())
    rgba = np.dstack([arr.astype(np.uint8), np.array(pilmask)])
    out = Image.fromarray(rgba, "RGBA")
    p = os.path.join(OUT, f"{name}-盔甲改色.png")
    out.save(p)
    print(f"{name}: 甲片mask {total_armor}px, 改色 {changed}px -> {p}")
    return out


def main():
    # ---- 彪将 ----
    # 三块甲片的椭圆区域（原图 1199x1312 坐标，取自带网格图的目测）
    # (cx, cy, rx, ry)：胸甲 / 左裙甲 / 右裙甲
    bj_ellipses = [
        (585, 515, 118, 78),   # 胸甲
        (450, 735, 92, 118),   # 左裙甲
        (690, 735, 92, 118),   # 右裙甲
    ]
    bj_seed = lambda r, g, b: np.zeros_like(r, dtype=bool)
    bj_keep = lambda r, g, b: np.zeros_like(r, dtype=bool)
    recolor("彪将", "clipboard-2026-11-22T13-56-07-151Z-11fe481e.jpg", "grey",
            bj_seed, (104, 124, 34), bj_keep, dil_n=0, solid=3, ellipses=bj_ellipses)

    # ---- 郭汜 ----
    # 种子：中性灰甲片（排除已抠掉的背景，排除白刀高光）
    gs_seed = lambda r, g, b: (np.abs(r - g) < 18) & (np.abs(g - b) < 20) & (r >= 52) & (r <= 168)
    # 保留：黑勾线、金色描边、紫色布料(r,g,b 中 g 最低且 r/b 偏高)
    gs_keep = lambda r, g, b: (
        (r + g + b < 138) |                       # 黑色勾线
        ((r > 155) & (g > 100) & (r > b + 60)) |  # 金色描边
        ((r > g + 22) & (b > g + 8))              # 紫色布料
    )
    recolor("郭汜", "clipboard-2026-11-22T13-56-07-154Z-c914b542.jpg", "grey",
            gs_seed, (150, 150, 156), gs_keep, dil_n=2)

    # ---- 对比图：左原图(抠背景) 右改色 ----
    names = ["彪将", "郭汜"]
    cw, ch = 460, 520
    sheet = Image.new("RGB", (2 * cw, len(names) * ch + 44), (238, 238, 242))
    dr = ImageDraw.Draw(sheet)
    try:
        ft = ImageFont.truetype(r"C:\Windows\Fonts\msyh.ttc", 18)
        fh = ImageFont.truetype(r"C:\Windows\Fonts\msyh.ttc", 15)
    except Exception:
        ft = fh = ImageFont.load_default()
    dr.text((12, 10), "盔甲改色（左=原图仅抠背景 / 右=仅改盔甲）", fill=(30, 30, 36), font=ft)
    hdr = ["原图", "盔甲改色"]
    for rr, nm in enumerate(names):
        y0 = 44 + rr * ch
        orig = Image.open(os.path.join(OUT, f"{nm}-原图透明.png")).convert("RGBA")
        new = Image.open(os.path.join(OUT, f"{nm}-盔甲改色.png")).convert("RGBA")
        for cc, tim in enumerate([orig, new]):
            t = tim.copy()
            t.thumbnail((cw - 20, ch - 40), Image.NEAREST)
            x = cc * cw + (cw - t.width) // 2
            y = y0 + 26 + (ch - 40 - t.height) // 2
            cell = 12
            for by in range(y, y + t.height, cell):
                for bx in range(x, x + t.width, cell):
                    sh = 224 if ((bx - x) // cell + (by - y) // cell) % 2 == 0 else 205
                    dr.rectangle([bx, by, min(bx + cell, x + t.width), min(by + cell, y + t.height)],
                                 fill=(sh, sh, sh))
            sheet.paste(t, (x, y), t)
            dr.text((cc * cw + 8, y0 + 6), f"{nm} · {hdr[cc]}", fill=(180, 40, 40), font=fh)
    p = os.path.join(OUT, "盔甲改色对比.png")
    sheet.save(p)
    print("wrote", p, sheet.size)


if __name__ == "__main__":
    main()
