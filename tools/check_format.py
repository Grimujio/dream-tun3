#!/usr/bin/env python3
"""Check C++ formatting with the repository .clang-format file.

Without --base every C++ file under include/, src/ and tests/ is checked. With
--base only files that changed relative to the given revision are checked, and
modified files are limited to the changed lines. The incremental mode keeps
historical formatting debt out of unrelated work; the whole-tree mode is the
eventual target once the backlog is formatted.
"""
from __future__ import annotations

import argparse
import difflib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
SOURCE_DIRS = ("include", "src", "tests")
SOURCE_EXTENSIONS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx", ".inl", ".ipp"}
CLANG_FORMAT_MAJOR = 20


def run(command: list[str], *, cwd: Path = ROOT) -> subprocess.CompletedProcess:
    result = subprocess.run(command, cwd=cwd, capture_output=True)
    if result.returncode != 0:
        stdout = result.stdout.decode("utf-8", "replace").strip()
        stderr = result.stderr.decode("utf-8", "replace").strip()
        raise SystemExit(f"Command failed: {' '.join(command)}\n{stdout}\n{stderr}")
    return result


def git(*arguments: str) -> str:
    return run(["git", *arguments]).stdout.decode("utf-8", "replace")


def all_source_files() -> list[str]:
    output = git("ls-files", "--cached", "--others", "--exclude-standard", "--", *SOURCE_DIRS)
    return sorted({line for line in output.splitlines() if is_source(line)})


def changed_source_files(base: str) -> list[str]:
    tracked = git(
        "diff", "--name-only", "--no-renames", "--diff-filter=ACMR", base, "--", *SOURCE_DIRS
    ).splitlines()
    untracked = git("ls-files", "--others", "--exclude-standard", "--", *SOURCE_DIRS).splitlines()
    return sorted({line for line in [*tracked, *untracked] if is_source(line)})


def is_source(path: str) -> bool:
    return Path(path).suffix.lower() in SOURCE_EXTENSIONS


def changed_lines(path: str, base: str) -> list[tuple[int, int]]:
    diff = git("diff", "--unified=0", "--no-color", "--no-renames", base, "--", path)
    ranges: list[tuple[int, int]] = []
    for match in re.finditer(r"^@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@", diff, re.MULTILINE):
        start = int(match.group(1))
        count = int(match.group(2)) if match.group(2) is not None else 1
        if count:
            ranges.append((start, start + count - 1))
    return ranges


def resolve_clang_format(explicit: str | None) -> str:
    candidate = explicit or os.environ.get("CLANG_FORMAT") or shutil.which("clang-format")
    if not candidate:
        raise SystemExit(
            "clang-format was not found. Install the pinned build with\n"
            f"  python -m pip install clang-format=={CLANG_FORMAT_MAJOR}.1.8\n"
            "and add its bin directory to PATH, or pass --clang-format <path>."
        )
    version = run([candidate, "--version"]).stdout.decode("utf-8", "replace")
    match = re.search(r"clang-format version (\d+)", version)
    if not match or int(match.group(1)) != CLANG_FORMAT_MAJOR:
        raise SystemExit(
            f"clang-format {CLANG_FORMAT_MAJOR}.x is required, found: {version.strip() or 'unknown'}\n"
            f"Install it with: python -m pip install clang-format=={CLANG_FORMAT_MAJOR}.1.8"
        )
    return candidate


def format_file(executable: str, path: Path, ranges: list[tuple[int, int]] | None) -> bytes:
    command = [executable, "--style=file", str(path)]
    if ranges is not None:
        for start, end in ranges:
            command.append(f"--lines={start}:{end}")
    return run(command).stdout


def fix_file(executable: str, path: Path, ranges: list[tuple[int, int]] | None) -> None:
    command = [executable, "--style=file", "-i", str(path)]
    if ranges is not None:
        for start, end in ranges:
            command.append(f"--lines={start}:{end}")
    run(command)


def normalize(data: bytes) -> str:
    return data.decode("utf-8").replace("\r\n", "\n")


def print_difference(path: Path, original: bytes, formatted: bytes) -> None:
    before = normalize(original).splitlines(keepends=True)
    after = normalize(formatted).splitlines(keepends=True)
    lines = list(difflib.unified_diff(before, after, fromfile=str(path), tofile="clang-format"))
    sys.stderr.writelines(lines[:120])
    if len(lines) > 120:
        sys.stderr.write(f"... {len(lines) - 120} more diff lines\n")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", help="check only changes relative to this revision")
    parser.add_argument("--all", action="store_true", help="check every C++ file")
    parser.add_argument("--fix", action="store_true", help="rewrite the changed lines instead of reporting")
    parser.add_argument("--clang-format", help="path to the clang-format executable")
    arguments = parser.parse_args()
    if arguments.base and arguments.all:
        parser.error("--base and --all are mutually exclusive")
    if arguments.fix and not arguments.base:
        parser.error("--fix requires --base so that only changed lines are rewritten")
    if arguments.base:
        git("rev-parse", "--verify", f"{arguments.base}^{{commit}}")
        files = changed_source_files(arguments.base)
    else:
        files = all_source_files()
    if not files:
        print("No C++ files to check.")
        return 0

    executable = resolve_clang_format(arguments.clang_format)
    failures: list[str] = []
    for relative in files:
        path = ROOT / relative
        if not path.is_file():
            continue
        ranges = None if arguments.base is None else changed_lines(relative, arguments.base)
        if ranges is not None and not ranges:
            continue
        original = path.read_bytes()
        formatted = format_file(executable, path, ranges)
        if normalize(formatted) != normalize(original):
            if arguments.fix:
                fix_file(executable, path, ranges)
                print(f"formatted: {relative}")
                continue
            failures.append(relative)
            print(f"not formatted: {relative}")
            print_difference(path, original, formatted)

    if failures:
        print(f"\n{len(failures)} file(s) need formatting.", file=sys.stderr)
        return 1
    action = "formatted" if arguments.fix else "checked"
    print(f"PASS clang-format ({len(files)} file(s) {action})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
