#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Compile/link selected Win3.1 VDD to RAW LE only (not an installable image).

Requires the actual board/platform configuration and Windows 3.1 ordinal
0Dh implementation. No default, filler or probe implementation accepted
implicitly. The eventual native compatibility packer/audit and runtime
qualification must precede installation.
"""
import argparse
from pathlib import Path
import os
import shutil
import subprocess
import sys
from build_native_all import FLAGS32

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "windows/win31/vxd/resident-sources.txt"


def resident_sources(board):
    if board not in ("vga", "et4k"):
        raise ValueError("unknown board")
    paths = [line.strip() for line in MANIFEST.read_text().splitlines()
             if line.strip() and not line.startswith("#")]
    if len(set(paths)) != len(paths):
        raise ValueError("duplicate source")
    for path in paths:
        if Path(path).is_absolute() or ".." in Path(path).parts or not (ROOT/path).is_file():
            raise ValueError("invalid source: " + path)
        if Path(path).suffix not in (".c", ".asm"):
            raise ValueError("unsupported resident source: " + path)
    return [p for p in paths if board == "et4k" or not p.startswith("hardware/tseng/")]


def plan(board, platform, update):
    sources = resident_sources(board) + [platform, update]
    inc = ["-i=include", "-i=windows/win31/vxd", "-i=hardware/vga_planar"]
    if board == "et4k":
        inc.append("-i=hardware/tseng/et4000ax")
    base = "build/vdd-raw/" + board
    commands = []
    objects = []
    for n, source in enumerate(sources):
        obj = "%s/r%03d.obj" % (base, n)
        if source.endswith(".c"):
            command = list(FLAGS32) + inc + ["-fo="+obj, source]
        else:
            command = ["wasm", "-q", "-fo="+obj, source]
        objects.append(obj)
        commands.append((command, obj))
    raw = base + "/PALVRAW.386"
    rsp = base + "/PALVRAW.LNK"
    link = "\n".join(["system win_vxd", "option nodefaultlibs", "option quiet",
                      "option map="+base+"/PALVRAW.MAP", "name "+raw] +
                     ["file "+p for p in objects] +
                     ["export VDD_DDB.1",
                      "segment class 'CODE' preload resident nondiscardable",
                      "segment class 'DATA' preload resident nondiscardable", ""])
    return commands, raw, rsp, link


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--board", required=True, choices=("vga", "et4k"))
    parser.add_argument("--platform", help="actual platform C provider under source tree")
    parser.add_argument("--update-service", help="actual ordinal 0Dh ASM under source tree")
    parser.add_argument("--list", action="store_true", help="list resident sources and required provider roles; no build")
    args = parser.parse_args()
    if args.list:
        for path in resident_sources(args.board):
            print(path)
        print("REQUIRED: platform C (pal_vdd_platform_config)")
        print("REQUIRED: service ASM (PAL_VDD_CHECK_UPDATE_SOON_SVC)")
        return
    if not args.platform or not args.update_service:
        parser.error("real selected --platform C and --update-service ASM are required; no raw link attempted")
    # Only source-tree paths, no arbitrary WLINK response directives.
    for path, suffix in ((args.platform, ".c"), (args.update_service, ".asm")):
        p = Path(path)
        if (p.is_absolute() or ".." in p.parts or p.suffix != suffix or
                not (ROOT/p).is_file() or path in resident_sources(args.board)):
            parser.error("invalid or duplicate provider source: "+path)
    if not os.environ.get("WATCOM") or any(not shutil.which(t) for t in ("wcc386","wasm","wlink")):
        parser.error("Open Watcom environment and wcc386/wasm/wlink are required")
    commands, raw, rsp, link = plan(args.board, args.platform, args.update_service)
    raw_path = ROOT/raw
    raw_path.parent.mkdir(parents=True, exist_ok=True)
    raw_path.unlink(missing_ok=True)
    try:
        for command, obj in commands:
            output = ROOT/obj
            output.unlink(missing_ok=True)
            subprocess.run(command, cwd=ROOT, check=True)
            if not output.is_file() or not output.stat().st_size:
                raise RuntimeError("compiler did not produce "+obj)
        (ROOT/rsp).write_text(link)
        subprocess.run(["wlink", "@"+rsp], cwd=ROOT, check=True)
        if not raw_path.is_file() or not raw_path.stat().st_size:
            raise RuntimeError("linker did not produce raw image")
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        raw_path.unlink(missing_ok=True)
        parser.exit(1, "Raw VDD link failed: %s\n" % error)
    print("Linked "+raw+" (RAW only; DO NOT INSTALL)")


if __name__ == "__main__":
    main()
