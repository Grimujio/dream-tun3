#!/usr/bin/env python3
"""Install the Android release APK on a connected device, removing the previous build first.

An overwrite install keeps the older build's app data, and the new build crashed at startup on top of
it (seen 2026-12-17), so the old package is uninstalled together with its data before the new APK is
installed. Saves on the device are lost.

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
PACKAGE = "com.tunshi.game"
CANDIDATE_APK = ROOT / "build" / "release-check" / "candidate" / "吞食天地3v1.5.6.apk"
BUILT_APK = ROOT / "android" / "app" / "build" / "outputs" / "apk" / "release" / "app-release.apk"
STAGED_APK = ROOT / "build" / "tmp" / "android-install" / "app-release.apk"
# adb reports these when no device can take the install; the uninstall step is skipped for the rest.
DEVICE_PROBLEMS = ("no devices", "more than one device", "device offline", "device unauthorized", "device not found")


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


def uninstall(adb):
    code, output = run(adb, "uninstall", PACKAGE)
    if output.startswith("Success"):
        print(f"removed {PACKAGE} with its data")
        return
    if any(problem in output for problem in DEVICE_PROBLEMS):
        raise SystemExit("no device can take the install; connect one and authorize this computer")
    if output:
        print(f"{PACKAGE} was not installed; nothing to remove")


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
    parser.add_argument("--serial", help="target device when several are connected")
    arguments = parser.parse_args()
    apk = arguments.apk or (CANDIDATE_APK if CANDIDATE_APK.is_file() else BUILT_APK)
    if not apk.is_file():
        raise SystemExit(f"APK not found: {apk}")
    adb = [find_adb(arguments.adb)]
    if arguments.serial:
        adb += ["-s", arguments.serial]
    uninstall(adb)
    staged, staging = installable(apk)
    try:
        code, output = run(adb, "install", str(staged))
    finally:
        if staging:
            shutil.rmtree(staging, ignore_errors=True)
    if code or not output.startswith("Success"):
        raise SystemExit("the APK was not installed; see the adb message above")
    print(f"installed {PACKAGE} from {apk}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
