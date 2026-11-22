#!/usr/bin/env python3
"""BOSS sprites reused anywhere in the full 138-enemy roster.

A "reuse group" = enemies sharing the exact same sprite resource signature
(idle first frame + tile bank + tile_base + palette_offset + palette), i.e. the
same artwork. We report every group that contains at least one BOSS and has
more than one member, so both BOSS<->BOSS and BOSS<->normal-monster reuse appear.
"""
import os, sys, re
from collections import defaultdict
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import render_enemy_gallery as G
from PIL import Image, ImageDraw, ImageFont

enemies = G.enemies
MD = r"D:\code\dream_tun3\analysis\battle-data-reference.md"

bosses = set()
for line in open(MD, encoding="utf-8"):
    cols = [c.strip() for c in line.strip().strip("|").split("|")]
    if len(cols) >= 11 and cols[0].isdigit() and cols[10] == "★":
        bosses.add(int(cols[0]))

def sig(eid):
    e = enemies[str(eid)]
    fid = e["idle"]["frames"][0][0]
    src = e if "tiles" in e else G._frame_source.get(fid)
    if not src:
        return ("nofile", fid)
    return (fid, src["tiles"], src["tile_base"], src["palette_offset"], tuple(src.get("palette", [])))

allids = sorted(int(k) for k in enemies)
groups = defaultdict(list)
for eid in allids:
    groups[sig(eid)].append(eid)

# groups containing a BOSS and reused (>1)
reuse = []
for s, members in groups.items():
    if len(members) > 1 and any(m in bosses for m in members):
        reuse.append((s, sorted(members)))
reuse.sort(key=lambda x: min(x[1]))
for _, m in reuse:
    for eid in m:
        pass

# ---- report ----
print("=== BOSS 图在全怪物中的复用 ===")
total_normal = 0
for s, members in reuse:
    nb = [i for i in members if i not in bosses]
    total_normal += len(nb)
    flag = "含普通怪" if nb else "仅BOSS"
    print(f"frame{s[0]} {s[1]} [{flag}] 共{len(members)}: " +
          " ".join(f"{i}{'*' if i in bosses else ''}:{G.names.get(i,'?')}" for i in members))
print("reuse groups:", len(reuse), " total normal-monster slots:", total_normal)

# ---- markdown ----
md = [
    "# BOSS 图在全怪物中的复用",
    "",
    f"以 42 个首胜 BOSS 的立绘为基准，检查它在**全部 138 个怪物**里被哪些单位复用。",
    f"共 **{len(reuse)} 组**存在复用；其中 **{sum(1 for _,m in reuse if any(i not in bosses for i in m))} 组**连普通怪物也共用同一张图。",
    "★ = 首胜 BOSS；其余为普通怪物。判定依据：idle 首帧 + 图块 bank + tile_base + palette_offset + 调色板完全相同，即同一张立绘。",
    "",
    "| 组 | 帧 | 图块 | 复用的怪物（★=BOSS） | 普通怪数 |",
    "|---:|---:|---|---|---:|",
]
for n, (s, members) in enumerate(reuse, 1):
    cells = "、".join(f"#{i:03d} {G.names.get(i,'?')}{'★' if i in bosses else ''}" for i in members)
    nb = sum(1 for i in members if i not in bosses)
    md.append(f"| {n} | {s[0]} | {s[1]} | {cells} | {nb} |")
md += [
    "",
    "## 说明",
    "",
    "- 复用最广的是 `frame550`（橙甲武将）：黄巾贼/盗贼/张宝/程远志/盗匪/山贼共 8 个 ID 共用一张图，其中 4 个是 BOSS。",
    "- BOSS 之间互相复用（如张辽×3、曹仁×3、吕布×2）只是子集；本表把普通怪也纳入，范围更全。",
    "- 个别单位（如 #057 曹仁 width=120、#059/#109 width=128）仅裁切宽度字段不同，立绘资源本身相同，归为一组。",
    "- 对照图：`duplicate-bosses.png`。生成脚本：`tools/render_duplicate_bosses.py`。",
]
open(r"D:\code\dream_tun3\analysis\enemy-gallery\duplicate-bosses.md", "w", encoding="utf-8").write("\n".join(md) + "\n")

# ---- visual sheet ----
CW, CH = 460, 260
COLS = 2
rows = (len(reuse) + COLS - 1) // COLS
header = 52
sheet = Image.new("RGB", (COLS * CW, header + rows * CH), (245, 245, 247))
dr = ImageDraw.Draw(sheet)
def font(sz):
    try:
        return ImageFont.truetype(r"C:\Windows\Fonts\msyh.ttc", sz)
    except Exception:
        return ImageFont.load_default()
f_t, f_s = font(20), font(11)
dr.text((12, 14), "BOSS 图被全怪物复用（★ = 首胜 BOSS，其余为普通怪）", fill=(28, 28, 34), font=f_t)

for gi, (s, members) in enumerate(reuse):
    r, c = divmod(gi, COLS)
    x0, y0 = c * CW, header + r * CH
    dr.rectangle([x0 + 4, y0 + 4, x0 + CW - 5, y0 + CH - 5], outline=(198, 198, 206), width=1)
    nb = sum(1 for i in members if i not in bosses)
    dr.text((x0 + 12, y0 + 9),
            f"frame{s[0]} {s[1]}  |  {len(members)} 个 ID，含 {nb} 个普通怪",
            fill=(70, 70, 80), font=f_s)
    n = len(members)
    slot_w = (CW - 20) // n
    img_y = y0 + 34
    max_h = 178
    for j, eid in enumerate(members):
        base = G.render_enemy(eid, scale=1)
        if base is None:
            continue
        scale = max(1, min((slot_w - 6) // base.width, max_h // base.height))
        im = base.resize((base.width * scale, base.height * scale), Image.NEAREST)
        sx = x0 + 10 + j * slot_w
        ax = sx + (slot_w - im.width) // 2
        ay = img_y + (max_h - im.height) // 2
        sheet.paste(im, (ax, ay), im)
        lbl = f"{'*' if eid in bosses else ''}#{eid:03d}"
        lw = dr.textlength(lbl, font=f_s)
        col = (180, 30, 30) if eid in bosses else (40, 40, 48)
        dr.text((sx + (slot_w - lw) // 2, y0 + 222), lbl, fill=col, font=f_s)

OUT = r"D:\code\dream_tun3\analysis\enemy-gallery\duplicate-bosses.png"
sheet.save(OUT)
print("wrote", OUT, sheet.size)
