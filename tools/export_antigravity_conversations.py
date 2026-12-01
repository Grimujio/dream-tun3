"""Export local Antigravity conversations into readable Markdown.

Antigravity keeps every conversation twice under its data directory:

* ``brain/<id>/.system_generated/logs/transcript_full.jsonl`` holds the steps
  its UI shows, one JSON record per line.
* ``conversations/<id>.db`` holds every step as a protobuf blob, including the
  ones the transcript leaves out (interrupted model responses, failed turns).

The transcript is the primary source because it is plain text.  The database
is copied to a temporary directory and used only to find and recover steps the
transcript lacks, so Antigravity's own files are never written to.  Exports go
to ``build/tmp/antigravity/`` by default and are meant to be deleted after use.

The record layout was read from a local install on 2026-12-01 and has no
official schema behind it; a new Antigravity version may change it.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import sqlite3
import sys
import tempfile
from collections import Counter
from datetime import datetime, timezone
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_DATA_DIR = Path(os.environ.get("ANTIGRAVITY_DATA_DIR") or Path.home() / ".gemini" / "antigravity")
DEFAULT_OUTPUT = ROOT / "build" / "tmp" / "antigravity"
MARKER = "<!-- antigravity-conversation-export"
DIALOGUE = "dialogue"
FULL = "full"
PLANNER_STEP = 15

USER_REQUEST = re.compile(r"<USER_REQUEST>\n(.*?)\n</USER_REQUEST>", re.S)
TOOL_STAMP = re.compile(r"^(?:Created At|Completed At): .*\n", re.M)
CJK = re.compile(r"[㐀-鿿]")
SLUG_KEEP = re.compile(r"[^\w㐀-鿿]+")
STATUS_LABEL = {3: "DONE", 6: "中断", 7: "ERROR"}


def read_varint(data: bytes, at: int) -> tuple[int, int]:
    value = shift = 0
    while True:
        if at >= len(data) or shift > 70:
            raise ValueError("truncated varint")
        byte = data[at]
        at += 1
        value |= (byte & 0x7F) << shift
        if not byte & 0x80:
            return value, at
        shift += 7


def read_fields(data: bytes):
    """Yield (field number, wire type, value) in wire order, without a schema."""
    at = 0
    while at < len(data):
        key, at = read_varint(data, at)
        number, wire = key >> 3, key & 7
        if number == 0:
            raise ValueError("field number 0")
        if wire == 0:
            value, at = read_varint(data, at)
        elif wire == 1:
            value, at = data[at:at + 8], at + 8
        elif wire == 2:
            size, at = read_varint(data, at)
            value, at = data[at:at + size], at + size
        elif wire == 5:
            value, at = data[at:at + 4], at + 4
        else:
            raise ValueError(f"wire type {wire}")
        if at > len(data):
            raise ValueError("truncated field")
        yield number, wire, value


def printable_text(data: bytes) -> str | None:
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError:
        return None
    return text if all(char.isprintable() or char in "\r\n\t" for char in text) else None


def is_prose(text: str) -> bool:
    return len(text) >= 2 and bool(re.search(r"\s", text) or CJK.search(text))


def recover_step(payload: bytes) -> tuple[str | None, list[str]]:
    """Best-effort time and text for a step the transcript lacks."""
    created, texts = None, []
    try:
        fields = list(read_fields(payload))
    except ValueError:
        return None, texts

    def visit(blob: bytes, depth: int) -> None:
        if depth > 6:
            return
        try:
            items = list(read_fields(blob))
        except ValueError:
            return
        for number, wire, value in items:
            if wire != 2:
                continue
            text = printable_text(value)
            if text is None:
                visit(value, depth + 1)
            elif is_prose(text) and text not in texts:
                texts.append(text)

    created = step_time(fields)
    visit(payload, 0)
    return created, texts[:3]


def step_time(fields: list) -> str | None:
    """The creation time sits at field 5.1.1 as Unix seconds."""
    try:
        for number, wire, value in fields:
            if number == 5 and wire == 2:
                for inner, inner_wire, inner_value in read_fields(value):
                    if inner == 1 and inner_wire == 2:
                        for clock, clock_wire, seconds in read_fields(inner_value):
                            if clock == 1 and clock_wire == 0:
                                return format_unix(seconds)
    except ValueError:
        pass
    return None


def format_unix(seconds: int) -> str:
    return datetime.fromtimestamp(seconds, timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def clip(text: str, limit: int) -> str:
    if limit and len(text) > limit:
        return text[:limit] + f"\n…（已截断，共 {len(text)} 字符）"
    return text


def copy_to_temp(source: Path, directory: Path) -> Path:
    """Copy a SQLite database with its write-ahead log so the original is not touched."""
    target = directory / "copy.db"
    shutil.copyfile(source, target)
    wal = Path(str(source) + "-wal")
    if wal.exists():
        shutil.copyfile(wal, directory / "copy.db-wal")
    return target


def open_copy(source: Path, directory: Path) -> sqlite3.Connection:
    return sqlite3.connect(copy_to_temp(source, directory))


def scratch_directory() -> tempfile.TemporaryDirectory:
    scratch = ROOT / "build" / "tmp"
    scratch.mkdir(parents=True, exist_ok=True)
    return tempfile.TemporaryDirectory(dir=scratch)


def annotation(data_dir: Path, conversation_id: str) -> tuple[str, bool]:
    path = data_dir / "annotations" / f"{conversation_id}.pbtxt"
    if not path.exists():
        return "", False
    text = path.read_text(encoding="utf-8")
    title = re.search(r'^title:\s*"(.*?)"', text, re.M)
    return (title.group(1) if title else "", "archived:true" in text.replace(" ", ""))


def list_conversations(data_dir: Path) -> list[dict]:
    summary = data_dir / "conversation_summaries.db"
    if not summary.exists():
        raise SystemExit(f"找不到会话列表数据库：{summary}")
    rows = []
    with scratch_directory() as temp:
        connection = open_copy(summary, Path(temp))
        try:
            ordered = connection.execute(
                "SELECT conversation_id, title, preview, step_count, last_modified_time, workspace_uris"
                " FROM conversation_summaries ORDER BY last_modified_time"
            ).fetchall()
        finally:
            connection.close()
    for conversation_id, title, preview, step_count, modified, workspaces in ordered:
        annotation_title, archived = annotation(data_dir, conversation_id)
        rows.append({
            "id": conversation_id,
            "title": title or annotation_title or preview or conversation_id,
            "archived": archived,
            "steps": step_count,
            "modified": str(modified)[:19],
            "workspaces": workspaces,
        })
    return rows


def slug(title: str) -> str:
    slug = SLUG_KEEP.sub("-", title).strip("-_")
    return slug[:24].strip("-_") or "untitled"


def user_text(record: dict, detail: str) -> str:
    content = record.get("content") or ""
    match = USER_REQUEST.search(content)
    if detail == FULL or not match:
        return content
    return match.group(1)


def tool_calls(record: dict, detail: str, limit: int) -> list[str]:
    calls = record.get("tool_calls") or []
    if detail == DIALOGUE:
        return []
    lines = []
    for call in calls:
        arguments = json.dumps(call.get("args"), ensure_ascii=False)
        lines.append(f"- `{call.get('name')}` {clip(arguments, limit)}")
    return lines


def media_lines(record: dict) -> list[str]:
    return [f"附件：{item.get('uri')}" for item in record.get("media") or [] if item.get("uri")]


def render_record(record: dict, detail: str, limit: int) -> list[str]:
    """Render one transcript record; an empty list means the record is left out."""
    kind = record.get("type")
    stamp = f" · {record['created_at']}" if record.get("created_at") else ""
    heading = f"## [{record.get('step_index')}]"

    if kind == "USER_INPUT":
        who = "用户" if record.get("source") == "USER_EXPLICIT" else f"用户输入（来源 {record.get('source')}）"
        return [f"{heading} {who}{stamp}", user_text(record, detail), *media_lines(record)]

    if kind == "CHECKPOINT":
        return [f"{heading} 上下文压缩摘要{stamp}", clip(record.get("content") or "", limit)]

    if kind == "PLANNER_RESPONSE":
        content = record.get("content") or ""
        thinking = record.get("thinking") or ""
        calls = tool_calls(record, detail, limit)
        if detail == DIALOGUE and not content.strip():
            return []
        lines = [f"{heading} 助手{stamp}"]
        if thinking and detail == FULL:
            lines += ["思考：", clip(thinking, limit)]
        if content.strip():
            lines.append(clip(content, limit))
        if calls:
            lines += ["工具调用：", *calls]
        return lines

    if detail == DIALOGUE:
        return []

    if kind == "GENERIC":
        status = "" if record.get("status") == "DONE" else f" · {record.get('status')}"
        lines = [f"{heading} 工具输出{stamp}{status}"]
        if record.get("error"):
            lines.append(f"错误：{record['error']}")
        lines.append(clip(TOOL_STAMP.sub("", record.get("content") or ""), limit))
        return [*lines, *media_lines(record)]

    if kind == "SYSTEM_MESSAGE":
        return [f"{heading} 系统消息{stamp}", clip(record.get("content") or "", limit)]

    return [f"{heading} 未知记录类型 {kind}{stamp}", clip(json.dumps(record, ensure_ascii=False), limit)]


def load_transcript(path: Path) -> dict[int, dict]:
    records = {}
    if not path.exists():
        return records
    with path.open(encoding="utf-8") as stream:
        for line in stream:
            if line.strip():
                record = json.loads(line)
                records[record["step_index"]] = record
    return records


def export_conversation(data_dir: Path, conversation: dict, output: Path, detail: str, limit: int) -> dict:
    conversation_id = conversation["id"]
    transcript = data_dir / "brain" / conversation_id / ".system_generated" / "logs" / "transcript_full.jsonl"
    database = data_dir / "conversations" / f"{conversation_id}.db"
    records = load_transcript(transcript)
    recovered = []
    with scratch_directory() as temp:
        connection = open_copy(database, Path(temp))
        try:
            steps = connection.execute("SELECT idx, step_type, status, step_payload FROM steps ORDER BY idx").fetchall()
        finally:
            connection.close()
    for index, step_type, status, payload in steps:
        if index in records or (step_type == PLANNER_STEP and detail == DIALOGUE):
            continue
        created, texts = recover_step(payload or b"")
        state = STATUS_LABEL.get(status, f"状态 {status}")
        lines = [f"## [{index}] 记录外的步骤（类型 {step_type}，{state}）" + (f" · {created}" if created else "")]
        lines += [clip(text, limit) for text in texts] or ["（无可恢复的文本）"]
        recovered.append((index, lines))

    lines = [
        MARKER,
        f"# {conversation['title']}",
        "",
        f"- 会话 ID：`{conversation_id}`",
        f"- 修改时间（UTC）：{conversation['modified']}",
        f"- 导出粒度：{detail}（时间均为 UTC）",
        f"- 来源：{transcript.name} 共 {len(records)} 步；数据库共 {len(steps)} 步，其中 {len(recovered)} 步不在记录文件里",
        "",
    ]
    rendered = {index: render_record(record, detail, limit) for index, record in records.items()}
    counted = Counter(record.get("type") for record in records.values())
    for index, block in sorted([*rendered.items(), *recovered]):
        if block:
            lines += block + [""]
    database_indexes = {step[0] for step in steps}
    path = output / f"{conversation_id[:8]}-{slug(conversation['title'])}.md"
    path.write_text("\n".join(lines).rstrip() + "\n", encoding="utf-8", newline="\n")
    return {
        "path": path,
        "records": len(records),
        "user_inputs": counted["USER_INPUT"],
        "assistant_replies": sum(1 for record in records.values() if record.get("type") == "PLANNER_RESPONSE" and (record.get("content") or "").strip()),
        "recovered": sorted(index for index, _ in recovered),
        "unseen": sorted(index for index in records if index not in database_indexes),
    }


def clear_previous_exports(output: Path) -> int:
    removed = 0
    for path in output.glob("*.md"):
        if path.read_text(encoding="utf-8", errors="replace").startswith(MARKER):
            path.unlink()
            removed += 1
    return removed


def select(conversations: list[dict], prefixes: list[str]) -> list[dict]:
    chosen = []
    for prefix in prefixes:
        matches = [conversation for conversation in conversations if conversation["id"].startswith(prefix)]
        if len(matches) != 1:
            raise SystemExit(f"会话 ID 前缀 {prefix!r} 匹配到 {len(matches)} 个，需要唯一")
        chosen.append(matches[0])
    return chosen


def main() -> int:
    parser = argparse.ArgumentParser(description="Export local Antigravity conversations to Markdown.")
    parser.add_argument("--data-dir", type=Path, default=DEFAULT_DATA_DIR, help="Antigravity data directory")
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT, help="directory receiving one Markdown file per conversation")
    parser.add_argument("--list", action="store_true", help="only list conversations")
    parser.add_argument("--conversation", action="append", default=[], metavar="PREFIX", help="export only conversations whose ID starts with this prefix; repeatable")
    parser.add_argument("--detail", choices=(DIALOGUE, FULL), default=DIALOGUE, help="dialogue: user messages, assistant replies and summaries; full: also thinking, tool calls, tool outputs and system messages")
    parser.add_argument("--max-record-chars", type=int, default=4000, help="clip long records to this many characters; 0 keeps everything")
    arguments = parser.parse_args()

    conversations = list_conversations(arguments.data_dir)
    if arguments.list:
        for conversation in conversations:
            flag = " [已归档]" if conversation["archived"] else ""
            print(f"{conversation['id'][:8]}  {conversation['modified']}  {conversation['steps']:>5} 步  {conversation['title']}{flag}")
        return 0

    chosen = select(conversations, arguments.conversation) if arguments.conversation else conversations
    arguments.output.mkdir(parents=True, exist_ok=True)
    clear_previous_exports(arguments.output)
    for conversation in chosen:
        result = export_conversation(arguments.data_dir, conversation, arguments.output, arguments.detail, arguments.max_record_chars)
        notes = []
        if result["recovered"]:
            notes.append(f"从数据库补回步骤 {', '.join(map(str, result['recovered']))}")
        if result["unseen"]:
            notes.append(f"记录文件里有而数据库没有的步骤 {', '.join(map(str, result['unseen']))}")
        print(f"{result['path'].name}  用户 {result['user_inputs']} 条  助手回复 {result['assistant_replies']} 条  记录 {result['records']} 步" + (f"  （{'；'.join(notes)}）" if notes else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
