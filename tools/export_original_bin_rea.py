"""Export the complete original BIN directly through REA/Rizin.

This tool intentionally does not read editable_assets or any current resource
catalog.  REA observes the selected BIN and Rizin writes each export artifact;
Python only orchestrates calls, validates completeness, and writes a manifest.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
ROM_SIZE = 0x200000
DISASSEMBLY_CHUNK_SIZE = 0x10000
EXPECTED_SHA256 = "bec5c182a166cd7862e9e2fbacf75d5115a6cd8cbd4d308a84e2e02c0746f6a9"
REA_VERSION = "rea-agents@6.7.0"


def digest(path: Path) -> str:
    value = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            value.update(block)
    return value.hexdigest()


def write_json(path: Path, value: object) -> None:
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def rizin_path_literal(path: Path) -> str:
    return path.resolve().as_posix()


def run_rea(source: Path, command: str, evidence_dir: Path, name: str, rizin: Path) -> dict:
    npx = shutil.which("npx")
    if not npx:
        raise RuntimeError("npx is required to run REA")
    arguments = [npx, "-y", REA_VERSION, "execute-rizin-command", str(source), command, "--format", "json", "--full-output"]
    environment = os.environ.copy()
    environment["REA_RIZIN_COMMAND"] = str(rizin.resolve())
    completed = subprocess.run(
        arguments,
        cwd=ROOT,
        env=environment,
        check=False,
        text=True,
        encoding="utf-8",
        capture_output=True,
    )
    try:
        envelope = json.loads(completed.stdout)
    except json.JSONDecodeError as error:
        raise RuntimeError(
            f"REA returned invalid JSON for {name}: {error}; stdout={completed.stdout!r}; "
            f"stderr={completed.stderr!r}"
        ) from error
    if completed.returncode != 0:
        raw = envelope.get("data", {}).get("raw_result", {})
        raise RuntimeError(
            f"REA command {name} process exited {completed.returncode}; "
            f"Rizin exit={raw.get('exit_code')}; stderr={completed.stderr!r}; "
            f"REA stdout={completed.stdout[:2000]!r}"
        )
    if not envelope.get("ok"):
        raise RuntimeError(f"REA command {name} failed: {completed.stdout}")
    data = envelope.get("data", {})
    raw = data.get("raw_result", {})
    if raw.get("exit_code") != 0:
        raise RuntimeError(
            f"Rizin command {name} exited with {raw.get('exit_code')}: "
            + str(raw.get("stderr", ""))
        )
    write_json(evidence_dir / f"{name}.json", envelope)
    return envelope


def export_outputs(source: Path, staging: Path, rizin: Path) -> list[dict]:
    evidence_dir = staging / "rea-evidence"
    evidence_dir.mkdir()
    common = "e io.va=false; e scr.color=0; e asm.arch=m68k; e asm.bits=32"

    exports = [
        {
            "name": "complete-bytes-hex",
            "file": "original-bin.hex",
            "kind": "hex-bytes",
            "format": "ascii-hex",
            "coverage": {"offset": 0, "length": ROM_SIZE},
            "command": f"{common}; p8 {ROM_SIZE} @ 0 > {rizin_path_literal(staging / 'original-bin.hex')}",
            "required": True,
        },
        {
            "name": "complete-hexdump",
            "file": "original-bin.hexdump.txt",
            "kind": "hexdump",
            "format": "text",
            "coverage": {"offset": 0, "length": ROM_SIZE},
            "command": f"{common}; px {ROM_SIZE} @ 0 > {rizin_path_literal(staging / 'original-bin.hexdump.txt')}",
            "required": True,
        },
        {
            "name": "binary-info",
            "file": "binary-info.json",
            "kind": "provider-metadata",
            "format": "json",
            "coverage": {"offset": 0, "length": ROM_SIZE},
            "command": f"{common}; ij > {rizin_path_literal(staging / 'binary-info.json')}",
            "required": True,
        },
        {
            "name": "sections",
            "file": "sections.json",
            "kind": "provider-metadata",
            "format": "json",
            "coverage": {"offset": 0, "length": ROM_SIZE},
            "command": f"{common}; iSj > {rizin_path_literal(staging / 'sections.json')}",
            "required": True,
        },
        {
            "name": "symbols",
            "file": "symbols.json",
            "kind": "provider-metadata",
            "format": "json",
            "coverage": {"offset": 0, "length": ROM_SIZE},
            "command": f"{common}; isj > {rizin_path_literal(staging / 'symbols.json')}",
            "required": True,
        },
        {
            "name": "entrypoints",
            "file": "entrypoints.json",
            "kind": "provider-metadata",
            "format": "json",
            "coverage": {"offset": 0, "length": ROM_SIZE},
            "command": f"{common}; iej > {rizin_path_literal(staging / 'entrypoints.json')}",
            "required": True,
        },
        {
            "name": "provider-strings",
            "file": "provider-strings.json",
            "kind": "provider-strings",
            "format": "json",
            "coverage": {"offset": 0, "length": ROM_SIZE},
            "command": f"{common}; izzj > {rizin_path_literal(staging / 'provider-strings.json')}",
            "required": False,
        },
        *[
            {
                "name": name,
                "file": f"{name}.txt",
                "kind": "linear-disassembly",
                "format": "text",
                "coverage": {"offset": offset, "length": length},
                "command": f"{common}; pD {length} @ {offset} > {rizin_path_literal(staging / f'{name}.txt')}",
                "required": True,
            }
            for name, offset, length in (
                ("critical-notice-party", 0x102C62, 128),
                ("critical-notice-enemy", 0x10259C, 126),
                ("cast-approach", 0x1037DA, 242),
                ("hero-flare-callback", 0x16F2FA, 488),
            )
        ],
    ]

    disassembly_dir = staging / "m68k-linear-disassembly"
    disassembly_dir.mkdir()
    for offset in range(0, ROM_SIZE, DISASSEMBLY_CHUNK_SIZE):
        name = f"m68k-linear-disassembly-{offset:08x}"
        filename = f"{offset:08x}-{offset + DISASSEMBLY_CHUNK_SIZE - 1:08x}.txt"
        exports.append(
            {
                "name": name,
                "file": f"m68k-linear-disassembly/{filename}",
                "kind": "linear-disassembly",
                "format": "text",
                "coverage": {"offset": offset, "length": DISASSEMBLY_CHUNK_SIZE},
                "command": (
                    f"{common}; pD {DISASSEMBLY_CHUNK_SIZE} @ {offset} > "
                    f"{rizin_path_literal(disassembly_dir / filename)}"
                ),
                "required": True,
            }
        )

    for item in exports:
        target = staging / item["file"]
        if target.exists():
            target.unlink()
        evidence = run_rea(source, item["command"], evidence_dir, item["name"], rizin)
        if item["required"] and not target.is_file():
            raise RuntimeError(f"Required REA export did not create {target}")
        if target.is_file() and target.stat().st_size == 0:
            raise RuntimeError(f"REA export is empty: {target}")
        item["rea_evidence"] = f"rea-evidence/{item['name']}.json"
        item["rea_evidence_id"] = evidence.get("data", {}).get("evidence_id")

    # Reconstruct the raw ROM from the complete REA hex observation.  This check
    # proves contiguous byte coverage without consulting any existing catalog.
    hex_path = staging / "original-bin.hex"
    hex_text = hex_path.read_text(encoding="ascii").strip()
    if len(hex_text) != ROM_SIZE * 2 or any(character not in "0123456789abcdefABCDEF" for character in hex_text):
        raise RuntimeError("REA p8 export does not contain exactly 2,097,152 bytes")
    exported_bytes = bytes.fromhex(hex_text)
    (staging / "original-bin-from-rea.bin").write_bytes(exported_bytes)
    if len(exported_bytes) != ROM_SIZE or digest(staging / "original-bin-from-rea.bin") != digest(source):
        raise RuntimeError("REA-exported bytes do not reproduce the source BIN")

    for item in exports:
        target = staging / item["file"]
        if target.is_file():
            item["sha256"] = digest(target)
            item["bytes"] = target.stat().st_size
    return exports


def make_manifest(source: Path, staging: Path, exports: list[dict], rizin: Path) -> dict:
    reconstructed = staging / "original-bin-from-rea.bin"
    return {
        "schema": 1,
        "kind": "original-bin-rea-direct-export",
        "source": {
            "name": source.name,
            "size": source.stat().st_size,
            "sha256": digest(source),
        },
        "rea": {
            "package": REA_VERSION,
            "operation": "execute-rizin-command",
            "provider": "rizin",
            "provider_executable": str(rizin.resolve()),
            "provider_sha256": digest(rizin),
            "architecture": "m68k",
            "io_va": False,
        },
        "coverage": {
            "offset": 0,
            "length": ROM_SIZE,
            "complete_contiguous_bytes": True,
            "reconstructed_sha256": digest(reconstructed),
            "source_and_export_match": digest(reconstructed) == digest(source),
        },
        "exports": exports,
        "explicit_non_inputs": [
            "editable_assets",
            "build resources",
            "current game source",
        ],
    }


def publish(staging: Path, output: Path) -> None:
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.exists():
        raise RuntimeError(f"Output already exists, preserve it and choose a new path: {output}")
    resolved_parent = output.parent.resolve()
    staging.resolve().parent.mkdir(parents=True, exist_ok=True)
    if staging.resolve().parent != resolved_parent:
        raise RuntimeError("Staging directory must be beside the output directory")
    staging.rename(output)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=ROOT / "吞食天地3.bin")
    parser.add_argument("--output", type=Path, default=ROOT / "build/original-bin-rea-direct")
    parser.add_argument(
        "--rizin",
        type=Path,
        default=Path(
            r"C:\Users\qianz\AppData\Local\Programs\Rizin\v0.9.1"
            r"\rizin-win-installer-clang_cl-64\bin\rizin.exe"
        ),
    )
    args = parser.parse_args()

    source = args.source.resolve()
    output = args.output.resolve()
    rizin = args.rizin.resolve()
    if not source.is_file():
        raise RuntimeError(f"Missing source BIN: {source}")
    if source.stat().st_size != ROM_SIZE:
        raise RuntimeError(f"Expected a 2 MiB BIN, got {source.stat().st_size} bytes")
    if digest(source) != EXPECTED_SHA256:
        raise RuntimeError(f"Unexpected original BIN SHA256: {digest(source)}")
    if not rizin.is_file():
        raise RuntimeError(f"Missing Rizin executable: {rizin}")
    if output.exists():
        raise RuntimeError(f"Output already exists, preserve it and choose a new path: {output}")

    output.parent.mkdir(parents=True, exist_ok=True)
    staging = Path(tempfile.mkdtemp(prefix=output.name + ".staging-", dir=output.parent))
    try:
        exports = export_outputs(source, staging, rizin)
        manifest = make_manifest(source, staging, exports, rizin)
        write_json(staging / "manifest.json", manifest)
        publish(staging, output)
    except Exception:
        if staging.exists():
            checked = staging.resolve()
            build_root = (ROOT / "build").resolve()
            if build_root not in checked.parents:
                raise RuntimeError(f"Refusing to clean staging outside build: {checked}")
            shutil.rmtree(checked)
        raise

    print(
        json.dumps(
            {
                "passed": True,
                "output": str(output),
                "source_sha256": EXPECTED_SHA256,
                "covered_bytes": ROM_SIZE,
                "exports": len(exports),
            },
            ensure_ascii=False,
        )
    )
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Exception as error:
        print(f"error: {error}", file=sys.stderr)
        raise SystemExit(1)
