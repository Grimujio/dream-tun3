#!/usr/bin/env python3
"""Seamless 2x2-quad WFC scene composer for 《吞食天地3》 editable_assets/scenes/.

Why this exists
---------------
Original MD scenes (e.g. forest roads using tileset ``df5d5a56b984a254``) encode
multi-tile trees, layered pine canopies, tree trunks, grass shadows, and sunlit
dirt patches across 32x32 block boundaries. Hand-assembling individual blocks or
procedural rectangles easily produces half-cut trees, mismatched tree heights,
or clipped dirt edges.

Method (Zero-Defect 2x2 Quad Grammar)
-------------------------------------
1. Pick a base reference scene and harvest ALL ``2x2`` block quads
   ``(tl, tr, bl, br)`` from every artist-authored scene sharing the exact same
   ``blocks`` table (restricted to the pure-terrain block vocabulary of the
   core training scenes so buildings/props never leak into wilderness maps).
2. Author a clean ASCII terrain mask for the target ``W x H`` map:
     - ``T`` : solid canopy (top border, e.g. ``{53, 71, 72, 105, 111}``)
     - ``#`` : blocked terrain (``passage != "open"``)
     - ``.`` : open walkable road/clearing (``passage == "open"``)
     - ``B`` : treasure cell: solved as open ground like ``.`` so the jar sits on a
       clearing block, then published with ``passage == "blocked"`` so the party
       cannot walk through the chest
     - ``g`` : pure grass block (block ``10`` for forest tileset)
     - `` `` : flexible transition zone (solver picks exact artist border/trunk/slope)
3. Solve the ``(W-1) x (H-1)`` grid of overlapping ``2x2`` quads using AC-3
   bitmask constraint propagation + MRV backtracking. Adjacent quads must agree
   on their shared 2-block edge.
4. Post-verify:
     - Every ``2x2`` window on the generated map exists verbatim in the original
       artist's quad table (mathematically preventing half-cut/mismatched tiles).
     - BFS reachability from entrance to exit and all treasure/POI coordinates: an
       open target must be reachable, a blocked target (a chest) must have a
       reachable neighbour to face it from.

Usage examples
--------------
  # Regenerate the two approved Hulao Pass forest maps (700E_0001/0002, 700F_0001/0002)
  python tools/scene_wfc_compose.py --preset hulao --write-scenes

  # Render PNG previews of the Hulao Pass maps without touching editable_assets
  python tools/scene_wfc_compose.py --preset hulao --preview-dir build/tmp

  # Compose a custom map from an ASCII mask file
  python tools/scene_wfc_compose.py --mask my_mask.txt \\
      --train 0402_0403 0403_0405 --extra 0200_0200 2003_2006 \\
      --seed 1 --output editable_assets/scenes/XXXX_0001/scene.json \\
      --preview build/tmp/my_preview.png
"""
from __future__ import annotations

import argparse
import json
import random
from collections import defaultdict, deque
from pathlib import Path
from typing import Iterable

ROOT = Path(__file__).resolve().parents[1]
SCENES_DIR = ROOT / "editable_assets" / "scenes"
TILESETS_DIR = SCENES_DIR / "tilesets"

DEFAULT_TRAIN = ("0402_0403", "0403_0405")
DEFAULT_EXTRA = ("0200_0200", "2003_2006")
DEFAULT_SOLID_CANOPY = frozenset({53, 71, 72, 105, 111})
DEFAULT_PURE_GRASS = frozenset({10})


def load_scene(scene_id: str) -> dict:
    return json.loads((SCENES_DIR / scene_id / "scene.json").read_text(encoding="utf-8"))


def render_scene_png(
    scene: dict,
    out_png: Path,
    grid: bool = False,
    markers: Iterable[tuple[int, int, str, tuple[int, int, int]]] = (),
) -> None:
    from PIL import Image, ImageDraw

    ts_img = Image.open(TILESETS_DIR / f"{scene['tileset']}.png")
    ts_px = ts_img.load()
    cols = scene["tile_sheet_columns"]
    pal: list[tuple[int, int, int]] = []
    for item in scene["palette"]:
        if isinstance(item, list):
            if len(item) == 3 and all(isinstance(x, int) for x in item):
                pal.append((item[0], item[1], item[2]))
            else:
                for c in item:
                    v = int(c.lstrip("#"), 16) if isinstance(c, str) else int(c)
                    pal.append(((v >> 16) & 255, (v >> 8) & 255, v & 255))
        else:
            v = int(item.lstrip("#"), 16) if isinstance(item, str) else int(item)
            pal.append(((v >> 16) & 255, (v >> 8) & 255, v & 255))

    w, h = scene["width"], scene["height"]
    img = Image.new("RGB", (w * 32, h * 32), pal[0])
    out = img.load()
    blocks = scene["blocks"]
    layout = scene["layout"]
    mode = ts_img.mode

    for by in range(h):
        for bx in range(w):
            base = layout[by][bx] * 16
            for cy in range(4):
                for cx in range(4):
                    cell = blocks[base + cy * 4 + cx]
                    t = cell["tile"]
                    if t is None:
                        continue
                    bank = cell["palette_bank"] * 16
                    fx, fy = cell["flip_x"], cell["flip_y"]
                    tx0, ty0 = (t % cols) * 8, (t // cols) * 8
                    ox, oy = bx * 32 + cx * 8, by * 32 + cy * 8
                    for py in range(8):
                        sy = 7 - py if fy else py
                        for px in range(8):
                            sx = 7 - px if fx else px
                            val = ts_px[tx0 + sx, ty0 + sy]
                            if isinstance(val, tuple):
                                val = val[0]
                            if mode == "L":
                                val = val // 17
                            out[ox + px, oy + py] = pal[bank + val] if val else pal[0]

    dr = ImageDraw.Draw(img)
    if grid:
        for bx in range(w):
            for by in range(h):
                dr.rectangle([bx * 32, by * 32, bx * 32 + 31, by * 32 + 31], outline=(80, 80, 80))
                col = (0, 255, 0) if scene["passage"][by][bx] == "open" else (255, 80, 80)
                dr.text((bx * 32 + 2, by * 32 + 2), f"{bx},{by}", fill=col)
                dr.text((bx * 32 + 2, by * 32 + 16), f"b{layout[by][bx]}", fill=(255, 255, 0))
    for mx, my, label, color in markers:
        x0, y0 = mx * 32 + 2, my * 32 + 2
        dr.rectangle([x0, y0, x0 + 27, y0 + 27], outline=color, width=2)
        dr.text((x0 + 3, y0 + 8), label, fill=color)

    out_png.parent.mkdir(parents=True, exist_ok=True)
    img.save(out_png)


def load_quad_grammar(
    train_scenes: Iterable[str] = DEFAULT_TRAIN,
    extra_scenes: Iterable[str] = DEFAULT_EXTRA,
) -> dict:
    train_list = list(train_scenes)
    if not train_list:
        raise ValueError("At least one training scene is required")
    ref = load_scene(train_list[0])
    ref_blocks = ref["blocks"]

    allowed_blocks: set[int] = set()
    for sid in train_list:
        s = load_scene(sid)
        if s["blocks"] != ref_blocks:
            raise ValueError(f"Training scene {sid} does not share the same block table as {train_list[0]}")
        for row in s["layout"]:
            allowed_blocks.update(row)

    block_pass_counts: dict[int, dict[str, int]] = defaultdict(lambda: defaultdict(int))
    quads: set[tuple[int, int, int, int]] = set()
    quad_weight: dict[tuple[int, int, int, int], int] = defaultdict(int)

    for sid in list(train_list) + list(extra_scenes):
        s = load_scene(sid)
        if s["blocks"] != ref_blocks:
            continue
        lay, pas = s["layout"], s["passage"]
        h, w = s["height"], s["width"]
        for y in range(h):
            for x in range(w):
                b = lay[y][x]
                if b in allowed_blocks:
                    block_pass_counts[b][pas[y][x]] += 1
        for y in range(h - 1):
            for x in range(w - 1):
                q = (lay[y][x], lay[y][x + 1], lay[y + 1][x], lay[y + 1][x + 1])
                if all(b in allowed_blocks for b in q):
                    quads.add(q)
                    quad_weight[q] += 1

    block_pass = {b: max(cnts.items(), key=lambda kv: kv[1])[0] for b, cnts in block_pass_counts.items()}
    return {
        "ref": ref,
        "allowed_blocks": allowed_blocks,
        "block_pass": block_pass,
        "quads": quads,
        "quad_weight": quad_weight,
    }


def solve_wfc_scene(
    terrain_mask: list[str],
    grammar: dict,
    seed: int = 1,
    max_steps: int = 60000,
    solid_canopy: frozenset[int] = DEFAULT_SOLID_CANOPY,
    pure_grass: frozenset[int] = DEFAULT_PURE_GRASS,
) -> dict | None:
    ref = grammar["ref"]
    allowed_blocks = grammar["allowed_blocks"]
    block_pass = grammar["block_pass"]
    quads = grammar["quads"]
    quad_weight = grammar["quad_weight"]

    h = len(terrain_mask)
    w = len(terrain_mask[0])
    if any(len(row) != w for row in terrain_mask):
        raise ValueError("All rows in terrain_mask must have equal width")
    qh, qw = h - 1, w - 1

    open_blocks = {b for b, p in block_pass.items() if p == "open"}
    blocked_blocks = {b for b, p in block_pass.items() if p != "open"}
    canopy_blocks = set(solid_canopy) & allowed_blocks
    grass_blocks = set(pure_grass) & allowed_blocks

    quad_list = sorted(quads)
    by_left: dict[tuple[int, int], int] = defaultdict(int)
    by_right: dict[tuple[int, int], int] = defaultdict(int)
    by_top: dict[tuple[int, int], int] = defaultdict(int)
    by_bot: dict[tuple[int, int], int] = defaultdict(int)
    for i, (tl, tr, bl, br) in enumerate(quad_list):
        bit = 1 << i
        by_left[(tl, bl)] |= bit
        by_right[(tr, br)] |= bit
        by_top[(tl, tr)] |= bit
        by_bot[(bl, br)] |= bit

    compat_r = [by_left[(tr, br)] for (tl, tr, bl, br) in quad_list]
    compat_l = [by_right[(tl, bl)] for (tl, tr, bl, br) in quad_list]
    compat_d = [by_top[(bl, br)] for (tl, tr, bl, br) in quad_list]
    compat_u = [by_bot[(tl, tr)] for (tl, tr, bl, br) in quad_list]

    cell_allowed: list[list[set[int]]] = [[allowed_blocks] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            ch = terrain_mask[y][x]
            if ch == "T" and canopy_blocks:
                cell_allowed[y][x] = canopy_blocks
            elif ch == "#":
                cell_allowed[y][x] = blocked_blocks
            elif ch in ".B":
                cell_allowed[y][x] = open_blocks
            elif ch == "g" and grass_blocks:
                cell_allowed[y][x] = grass_blocks
            else:
                cell_allowed[y][x] = allowed_blocks

    domains = [[0] * qw for _ in range(qh)]
    for qy in range(qh):
        for qx in range(qw):
            a0, a1 = cell_allowed[qy][qx], cell_allowed[qy][qx + 1]
            a2, a3 = cell_allowed[qy + 1][qx], cell_allowed[qy + 1][qx + 1]
            mask = 0
            for i, (tl, tr, bl, br) in enumerate(quad_list):
                if tl in a0 and tr in a1 and bl in a2 and br in a3:
                    mask |= 1 << i
            if mask == 0:
                return None
            domains[qy][qx] = mask

    def propagate(doms: list[list[int]], queue: deque[tuple[int, int]]) -> bool:
        in_q = set(queue)
        while queue:
            qx, qy = queue.popleft()
            in_q.discard((qx, qy))
            m = doms[qy][qx]
            if m == 0:
                return False
            ar = al = ad = au = 0
            tmp = m
            while tmp:
                lsb = tmp & -tmp
                idx = lsb.bit_length() - 1
                tmp ^= lsb
                ar |= compat_r[idx]
                al |= compat_l[idx]
                ad |= compat_d[idx]
                au |= compat_u[idx]
            for nx, ny, allow in (
                (qx + 1, qy, ar),
                (qx - 1, qy, al),
                (qx, qy + 1, ad),
                (qx, qy - 1, au),
            ):
                if 0 <= nx < qw and 0 <= ny < qh:
                    nm = doms[ny][nx] & allow
                    if nm != doms[ny][nx]:
                        if nm == 0:
                            return False
                        doms[ny][nx] = nm
                        if (nx, ny) not in in_q:
                            queue.append((nx, ny))
                            in_q.add((nx, ny))
        return True

    if not propagate(domains, deque((qx, qy) for qy in range(qh) for qx in range(qw))):
        return None

    rng = random.Random(seed)
    weights = [quad_weight[q] for q in quad_list]
    steps = [0]

    def backtrack(doms: list[list[int]]) -> list[list[int]] | None:
        steps[0] += 1
        if steps[0] > max_steps:
            return None
        best = None
        best_cnt = 10**9
        for qy in range(qh):
            for qx in range(qw):
                c = doms[qy][qx].bit_count()
                if 1 < c < best_cnt:
                    best_cnt = c
                    best = (qx, qy)
        if best is None:
            return doms
        qx, qy = best
        m = doms[qy][qx]
        cands = []
        tmp = m
        while tmp:
            lsb = tmp & -tmp
            cands.append(lsb.bit_length() - 1)
            tmp ^= lsb
        cands.sort(key=lambda idx: rng.random() ** (1.0 / (weights[idx] + 0.5)), reverse=True)
        for idx in cands:
            child = [row[:] for row in doms]
            child[qy][qx] = 1 << idx
            if propagate(child, deque([(qx, qy)])):
                res = backtrack(child)
                if res is not None:
                    return res
        return None

    solved = backtrack(domains)
    if solved is None:
        return None

    layout = [[0] * w for _ in range(h)]
    for qy in range(qh):
        for qx in range(qw):
            tl, tr, bl, br = quad_list[solved[qy][qx].bit_length() - 1]
            layout[qy][qx] = tl
            layout[qy][qx + 1] = tr
            layout[qy + 1][qx] = bl
            layout[qy + 1][qx + 1] = br

    # Hard verification: every 2x2 quad in the final map MUST be in the artist quad table.
    for y in range(h - 1):
        for x in range(w - 1):
            q = (layout[y][x], layout[y][x + 1], layout[y + 1][x], layout[y + 1][x + 1])
            if q not in quads:
                raise AssertionError(f"Unverified 2x2 quad at ({x},{y}): {q}")

    passage = [[block_pass[layout[y][x]] for x in range(w)] for y in range(h)]
    # A chest keeps its clearing block but blocks the party like every authored jar cell.
    for y, row in enumerate(terrain_mask):
        for x, ch in enumerate(row):
            if ch == "B":
                passage[y][x] = "blocked"
    scene = dict(ref)
    scene["width"] = w
    scene["height"] = h
    scene["layout"] = layout
    scene["passage"] = passage
    return scene


def verify_reachability(scene: dict, start: tuple[int, int], targets: Iterable[tuple[str, tuple[int, int]]]) -> bool:
    """An open target must be reachable; a blocked target (a chest) needs a reachable neighbour."""
    w, h = scene["width"], scene["height"]
    pas = scene["passage"]
    if pas[start[1]][start[0]] != "open":
        return False
    q = deque([start])
    seen = {start}
    while q:
        x, y = q.popleft()
        for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            nx, ny = x + dx, y + dy
            if 0 <= nx < w and 0 <= ny < h and (nx, ny) not in seen and pas[ny][nx] == "open":
                seen.add((nx, ny))
                q.append((nx, ny))

    def faceable(pos: tuple[int, int]) -> bool:
        x, y = pos
        if pas[y][x] == "open":
            return pos in seen
        return any((x + dx, y + dy) in seen for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)))

    return all(faceable(pos) for _, pos in targets)


def with_entry(scene: dict, x_cell: int, y_cell: int, direction: str, cam_x: int, cam_y: int) -> dict:
    """Return a shallow copy of scene with updated pixel entry & camera_cells."""
    copy = dict(scene)
    copy["entry"] = {"x": x_cell * 32, "y": y_cell * 32, "direction": direction}
    copy["camera_cells"] = {"x": cam_x, "y": cam_y}
    return copy


# =============================================================================
# Approved Presets: 讨董/虎牢前道一 (700E) & 讨董/虎牢前道二 (700F)
# =============================================================================
# B marks a treasure cell declared in editable_assets/documents/json/inventory.json:
# it solves as clearing ground and is published as a blocked passage.
HULAO_MASK_1 = [
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTT",  # 0  北林顶（纯密林树冠）
    "############################",  # 1
    "##                        ##",  # 2  北林缘过渡
    "##  .B..   ##   ..B.      ##",  # 3  B3(5,3) 与 B1(18,3)
    "##  ....   ##   ....      ##",  # 4
    "##  ..            ..   ...  ",  # 5
    "   ...   ######   ..   .....",  # 6  中央密林带
    "......   ######   ..........",  # 7  西口(0,7) <---- 东口(27,7)
    "......   ######   ..........",  # 8
    "   ...            ..   ...  ",  # 9
    "##  ....   ....   ..      ##",  # 10
    "##  ....   .B..   ..      ##",  # 11 B2(12,11)
    "##                        ##",  # 12 南林缘过渡
    "############################",  # 13
    "############################",  # 14 南林底
]

HULAO_MASK_2 = [
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTT",  # 0
    "############################",  # 1
    "##               ######   ##",  # 2  东段北林伸出
    "##  ....   ..B.  ######   ##",  # 3  B5(13,3)
    "##  ....   ....           ##",  # 4
    "##  ..     ....         ..  ",  # 5
    "   ...     ..             ..",  # 6
    "......     ..   ###    .....",  # 7  西口(0,7) <---- 东口(27,7)
    "......     ###  ###    .....",  # 8  中央南林丘
    "   ..     ####         ...  ",  # 9
    "##  .B..  ####   ...B.    ##",  # 10 B6(5,10) & B4(20,10)
    "##  ....  ####   .....    ##",  # 11
    "##        ####            ##",  # 12
    "############################",  # 13
    "############################",  # 14
]


def run_hulao_preset(write_scenes: bool, preview_dir: Path | None) -> None:
    grammar = load_quad_grammar()
    m1 = solve_wfc_scene(HULAO_MASK_1, grammar, seed=1)
    m2 = solve_wfc_scene(HULAO_MASK_2, grammar, seed=1)
    if m1 is None or m2 is None:
        raise RuntimeError("Failed to solve Hulao Pass preset scenes")

    m1_targets = [("OUT", (0, 7)), ("B1", (18, 3)), ("B2", (12, 11)), ("B3", (5, 3))]
    m2_targets = [("OUT", (0, 7)), ("B4", (20, 10)), ("B5", (13, 3)), ("B6", (5, 10))]
    if not verify_reachability(m1, (27, 7), m1_targets):
        raise RuntimeError("Hulao Map 1 reachability failed")
    if not verify_reachability(m2, (27, 7), m2_targets):
        raise RuntimeError("Hulao Map 2 reachability failed")

    if preview_dir is not None:
        render_scene_png(
            m1,
            preview_dir / "hulao_forest_1.png",
            markers=[(27, 7, "IN", (0, 255, 255)), (0, 7, "OUT", (0, 255, 128))]
            + [(x, y, lbl, (255, 230, 0)) for lbl, (x, y) in m1_targets[1:]],
        )
        render_scene_png(
            m2,
            preview_dir / "hulao_forest_2.png",
            markers=[(27, 7, "IN", (0, 255, 255)), (0, 7, "OUT", (0, 255, 128))]
            + [(x, y, lbl, (255, 230, 0)) for lbl, (x, y) in m2_targets[1:]],
        )

    if write_scenes:
        # 700E_0001: East entrance facing west; 700E_0002: West return entrance facing east
        # 700F_0001: East entrance facing west; 700F_0002: West return entrance facing east
        outputs = {
            "700E_0001": with_entry(m1, 26, 7, "west", 18, 4),
            "700E_0002": with_entry(m1, 1, 7, "east", 0, 4),
            "700F_0001": with_entry(m2, 26, 7, "west", 18, 4),
            "700F_0002": with_entry(m2, 1, 7, "east", 0, 4),
        }
        for sid, data in outputs.items():
            out_path = SCENES_DIR / sid / "scene.json"
            out_path.parent.mkdir(parents=True, exist_ok=True)
            out_path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
            print(f"Wrote {out_path} ({data['width']}x{data['height']}, entry={data['entry']})")


def main() -> None:
    parser = argparse.ArgumentParser(description="Seamless 2x2-quad WFC scene composer")
    parser.add_argument("--preset", choices=["hulao"], help="Run a built-in map preset")
    parser.add_argument("--write-scenes", action="store_true", help="Write preset outputs to editable_assets/scenes/")
    parser.add_argument("--preview-dir", type=Path, help="Directory to render preset PNG previews")
    parser.add_argument("--mask", type=Path, help="ASCII terrain mask file for custom map synthesis")
    parser.add_argument("--train", nargs="+", default=list(DEFAULT_TRAIN), help="Core training scene IDs")
    parser.add_argument("--extra", nargs="*", default=list(DEFAULT_EXTRA), help="Extra same-blocks scene IDs")
    parser.add_argument("--seed", type=int, default=1, help="Random seed")
    parser.add_argument("--output", type=Path, help="Output scene.json path (custom mode)")
    parser.add_argument("--preview", type=Path, help="Output PNG preview path (custom mode)")
    args = parser.parse_args()

    if args.preset == "hulao":
        run_hulao_preset(args.write_scenes, args.preview_dir)
        return

    if not args.mask:
        parser.error("Specify either --preset or --mask")

    mask_lines = [line.rstrip("\r\n") for line in args.mask.read_text(encoding="utf-8").splitlines() if line.strip()]
    grammar = load_quad_grammar(args.train, args.extra)
    scene = solve_wfc_scene(mask_lines, grammar, seed=args.seed)
    if scene is None:
        raise SystemExit("No valid 2x2-quad solution found; try relaxing transition spaces or changing --seed")
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(scene, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        print(f"Wrote {args.output}")
    if args.preview:
        render_scene_png(scene, args.preview)
        print(f"Rendered {args.preview}")


if __name__ == "__main__":
    main()
