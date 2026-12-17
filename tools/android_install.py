#!/usr/bin/env python3
"""Install the Android release APK on a connected device, keeping the installed build's data.

An overwrite install keeps saves and settings: the app re-extracts its content whenever the APK's
content differs from what is on the device (see ensureExtractedContent in src/app/android.cpp).

Usage:
  python tools/android_install.py                   # install the synced candidate APK
  python tools/android_install.py --apk <file>      # install another APK
  python tools/android_install.py --adb <adb>       # adb is not on PATH and ANDROID_HOME is not set
  python tools/android_install.py --serial <device> # several devices are connected

adb is looked up in --adb, then in $ANDROID_SDK_ROOT or $ANDROID_HOME, then on PATH.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CANDIDATE_APK = ROOT / "build" / "release-check" / "candidate" / "吞食天地3v1.6.0.apk"
BUILT_APK = ROOT / "android" / "app" / "build" / "outputs" / "apk" / "release" / "app-release.apk"
STAGED_APK = ROOT / "build" / "tmp" / "android-install" / "app-release.apk"


def find_adb(explicit):
    if explicit:
        return explicit
    for variable in ("ANDROID_SDK_ROOT", "ANDROID_HOME"):
        root = os.environ.get(variable)
        if root:
            candidate = Path(root) / "platform-tools" / ("adb.exe" if os.name == "nt" else "adb")
            if candidate.is_file():
                return str(candidate)
    found = shutil.which("adb")
    if found:
        return found
    raise SystemExit("adb was not found: pass --adb <path>, set ANDROID_HOME, or put adb on PATH")


def run(adb, *arguments):
    result = subprocess.run([*adb, *arguments], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    output = result.stdout.decode("utf-8", "replace").strip()
    if output:
        print(output)
    return result.returncode, output


def installable(apk):
    """adb on Windows can mangle a non-ASCII path, so such an APK is staged under an ASCII name."""
    if str(apk).isascii():
        return apk, None
    STAGED_APK.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(apk, STAGED_APK)
    return STAGED_APK, STAGED_APK.parent


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--apk", type=Path, help="APK to install (default: the synced candidate APK)")
    parser.add_argument("--adb", help="path to the adb executable")
    parser.add_argument("--serial", help="target device when several devices are connected")
    arguments = parser.parse_args()
    apk = arguments.apk or (CANDIDATE_APK if CANDIDATE_APK.is_file() else BUILT_APK)
    if not apk.is_file():
        raise SystemExit(f"APK not found: {apk}")
    adb = [find_adb(arguments.adb)]
    if arguments.serial:
        adb += ["-s", arguments.serial]
    staged, staging = installable(apk)
    try:
        code, output = run(adb, "install", "-r", str(staged))
    finally:
        if staging:
            shutil.rmtree(staging, ignore_errors=True)
    # A streamed install prints its progress first, so the verdict is the last line.
    if code or output.splitlines()[-1:] != ["Success"]:
        raise SystemExit("the APK was not installed; see the adb message above")
    print(f"installed {apk}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
