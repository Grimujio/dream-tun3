#!/usr/bin/env python3
"""把 polished_dialogue/ 的润色稿应用回可编辑资源包。

资源包通过 text_sources/manifest.json 的 streams[].source 指向 NNNN.json，
文件名即唯一标识；覆盖同名文件后，资源编译自动读取新台词，manifest 无需改动。

用法：
    python tools/apply_polished_dialogue.py            # 预览（默认，不写入）
    python tools/apply_polished_dialogue.py --apply     # 真正覆盖（自动备份）
    python tools/apply_polished_dialogue.py --apply --no-backup

覆盖前会校验：文件在 manifest 中已登记、JSON 结构合法、control 符与原文一致。
"""
import argparse
import csv
import glob
import json
import os
import shutil
import sys
from collections import defaultdict
from datetime import datetime

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "editable_assets", "text_sources")
CSV = os.path.join(ROOT, "polished_dialogue", "台词对照表.csv")


def load():
    manifest = json.load(open(os.path.join(SRC, "manifest.json"), encoding="utf-8"))
    registered = {e["source"] for e in manifest["streams"]}
    rows = list(csv.reader(open(CSV, encoding="utf-8-sig")))
    # 找出实际有改动的文件（右列 != 左列），跳过表头
    changed = defaultdict(list)
    for r in rows:
        if len(r) >= 5 and r[3] != "文本流" and r[1] != r[0]:
            changed[r[3]].append((r[0], r[1]))
    # 定位每个改动文件所在的润色稿路径
    polished = {}
    for p in glob.glob(os.path.join(ROOT, "polished_dialogue", "ch*", "[0-9]*.json")):
        polished[os.path.basename(p)] = p
    return registered, changed, polished


def check(fn, changed_rows, polished):
    """返回 (dst, src, error)；error 为 None 表示校验通过。"""
    if fn not in registered_all:
        return None, None, f"{fn}: 未在 manifest 登记"
    if fn not in polished:
        return None, None, f"{fn}: 找不到润色稿文件"
    dst = os.path.join(SRC, fn)
    if not os.path.exists(dst):
        return None, None, f"{fn}: 原资源包中不存在"
    try:
        new = json.load(open(polished[fn], encoding="utf-8"))
        old = json.load(open(dst, encoding="utf-8"))
    except Exception as e:
        return None, None, f"{fn}: JSON 解析失败 {e}"
    # control 结构必须一致
    co = [p for p in old.get("parts", []) if "control" in p]
    cn = [p for p in new.get("parts", []) if "control" in p]
    if co != cn or len(old.get("parts", [])) != len(new.get("parts", [])):
        return None, None, f"{fn}: control/parts 结构与原文不一致"
    # 新文本必须确实包含 CSV 记录的新台词
    new_texts = [p["text"] for p in new.get("parts", []) if "text" in p]
    for _, new_line in changed_rows:
        if not any(new_line in t or t in new_line for t in new_texts):
            return None, None, f"{fn}: 润色稿未包含 CSV 新台词 {new_line[:30]!r}"
    return dst, polished[fn], None


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--apply", action="store_true", help="真正覆盖（默认仅预览）")
    ap.add_argument("--no-backup", action="store_true", help="覆盖时不备份")
    args = ap.parse_args()

    registered_all, changed, polished = load()
    print(f"润色稿实际改动文件: {len(changed)} 个\n")

    plan, errors = [], []
    for fn in sorted(changed):
        dst, src, err = check(fn, changed[fn], polished)
        if err:
            errors.append(err)
        else:
            plan.append((fn, src, dst, len(changed[fn])))

    if errors:
        print("校验失败，已中止：")
        for e in errors:
            print("  -", e)
        sys.exit(1)

    if not args.apply:
        print("以下为预览（未写入），加 --apply 才会覆盖：")
        for fn, src, dst, n in plan:
            print(f"  {fn}: {n} 句  {os.path.basename(os.path.dirname(src))} -> text_sources/")
        print(f"\n共 {len(plan)} 个文件待覆盖。")
        sys.exit(0)

    ts = datetime.now().strftime("%Y%m%d_%H%M%S")
    backup = os.path.join(ROOT, "polished_dialogue", f"_backup_{ts}")
    os.makedirs(backup, exist_ok=True)
    for fn, src, dst, n in plan:
        if not args.no_backup:
            shutil.copy2(dst, os.path.join(backup, fn))
        shutil.copy2(src, dst)
    print(f"已覆盖 {len(plan)} 个文件。")
    if not args.no_backup:
        print(f"原文件备份于: {backup}")
    print("下一步：重新运行资源编译即可生效。")
