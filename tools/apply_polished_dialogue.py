"""Preview and apply dialogue edits from an explicit directory and CSV mapping."""
import argparse
from collections import defaultdict
import csv
from datetime import datetime
import json
import os
from pathlib import Path
import shutil
import tempfile

from resource_pipeline import ROOT, read_json, safe


def prepare(source, drafts, mapping):
    registered = {entry["source"] for entry in read_json(source / "manifest.json")["streams"]}
    changes = defaultdict(list)
    with mapping.open(encoding="utf-8-sig", newline="") as stream:
        for row in csv.reader(stream):
            if len(row) >= 5 and row[3] != "文本流" and row[1] != row[0]:
                changes[row[3]].append(row[1])
    candidates = {}
    for path in sorted(drafts.glob("ch*/[0-9]*.json")):
        if path.name not in changes:
            continue
        if path.name in candidates and candidates[path.name].read_bytes() != path.read_bytes():
            raise ValueError(f"多份润色稿使用相同文件名 {path.name}")
        candidates.setdefault(path.name, path)

    plan = []
    for name, lines in sorted(changes.items()):
        if name not in registered:
            raise ValueError(f"{name} 未在文本清单登记")
        if name not in candidates:
            raise ValueError(f"{name} 缺少润色稿")
        destination = safe(source, name)
        draft = candidates[name]
        before, after = destination.read_bytes(), draft.read_bytes()
        old, new = json.loads(before), json.loads(after)
        old_parts, new_parts = old["parts"], new["parts"]
        controls = lambda parts: [("control", part) if "control" in part else ("text", None) for part in parts]
        if any(old.get(field) != new.get(field) for field in ("schema", "name", "shape")) or controls(old_parts) != controls(new_parts):
            raise ValueError(f"{name} 的控制符或段落结构已改变")
        texts = [part["text"] for part in new_parts if "text" in part]
        for line in lines:
            if not any(line in text or text in line for text in texts):
                raise ValueError(f"{name} 的润色稿缺少对照表台词 {line[:30]!r}")
        plan.append((destination, draft, before, after, len(lines)))
    return plan


def replace_text(path, data):
    handle, name = tempfile.mkstemp(dir=path.parent, prefix=path.name + ".")
    staging = Path(name)
    try:
        with os.fdopen(handle, "wb") as stream:
            stream.write(data)
        shutil.copymode(path, staging)
        os.replace(staging, path)
    finally:
        staging.unlink(missing_ok=True)


def apply(plan, backup):
    if backup is not None:
        backup.mkdir(parents=True, exist_ok=False)
        for destination, _, before, _, _ in plan:
            (backup / destination.name).write_bytes(before)
    published = []
    try:
        for destination, _, before, after, _ in plan:
            if destination.read_bytes() != before:
                raise ValueError(f"原文在校验后有改动 {destination}")
            replace_text(destination, after)
            published.append((destination, before))
    except (OSError, ValueError):
        for destination, before in reversed(published):
            replace_text(destination, before)
        raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--drafts", required=True, type=Path)
    parser.add_argument("--mapping", type=Path)
    parser.add_argument("--source", type=Path, default=ROOT / "editable_assets")
    parser.add_argument("--apply", action="store_true", help="确认覆盖，默认仅预览")
    parser.add_argument("--no-backup", action="store_true", help="应用时跳过持久备份")
    args = parser.parse_args()
    drafts = args.drafts.resolve()
    mapping = args.mapping or drafts / "台词对照表.csv"
    try:
        plan = prepare(args.source / "text_sources", drafts, mapping)
        if not args.apply:
            for destination, draft, _, _, count in plan:
                print(f"{destination.name}  {count} 句  {draft.parent.name}")
            print(f"共 {len(plan)} 个文件待覆盖")
            return
        if plan:
            stamp = datetime.now().strftime("%Y%m%d-%H%M%S-%f")
            directory = None if args.no_backup else ROOT / "build" / "dialogue-backups" / stamp
            apply(plan, directory)
            if directory is not None:
                print(f"备份目录 {directory}")
        print(f"已覆盖 {len(plan)} 个文件")
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
