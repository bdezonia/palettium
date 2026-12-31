#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Compile/link selected Win3.1 VDD to RAW LE only (not an installable image).

Defaults to the single-system platform. The private guest lab is link-only.
Strict mode requires a real Windows 3.1 ordinal 0Dh implementation.
The system-only lab entry handles full-screen update hints. Pack and audit
the raw image separately before native use.
"""
import argparse
from pathlib import Path
import os
import shutil
import subprocess
from build_native_all import FLAGS32

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / "windows/win31/vxd/resident-sources.txt"
GUEST_PAGE = "windows/win31/vxd/palb8.asm"
GUEST_CLOCK = "windows/win31/vxd/palclock.asm"
LAB_UPDATE = "windows/win31/vxd/palvupdstop.asm"
ET_BOARD = "windows/win31/vxd/boards/pal_vdd_board_et4k.c"
VGA_BOARD = "windows/win31/vxd/boards/pal_vdd_board_vga.c"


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
    return [p for p in paths if
            (board == "et4k" and p != VGA_BOARD) or
            (board == "vga" and p != ET_BOARD and not p.startswith("hardware/tseng/"))]


def plan(board, update, trace=False, com2=False, private=False):
    if private and (trace or update != LAB_UPDATE):
        raise ValueError("private guest lab requires the untraced lab entry")
    if com2 and not trace:
        raise ValueError("COM2 capture requires ISABugger lab trace")
    if trace and update != LAB_UPDATE:
        raise ValueError("ISABugger trace requires explicit lab provider")
    if update in (GUEST_CLOCK,GUEST_PAGE):
        raise ValueError("private guest helper is not an update provider")
    sources = resident_sources(board) + [update] + ([GUEST_CLOCK,GUEST_PAGE] if private else [])
    inc = ["-i=include", "-i=windows/win31/vxd", "-i=hardware/vga_planar"]
    if board == "et4k":
        inc.append("-i=hardware/tseng/et4000ax")
    base = ("build/vdd-guest/" if private else "build/vdd-raw/") + board
    commands = []
    objects = []
    for n, source in enumerate(sources):
        obj = "%s/r%03d.obj" % (base, n)
        if source.endswith(".c"):
            command = list(FLAGS32) + inc + (["-dPAL_PRIVATE_GUEST_LAB"] if private else []) + (["-dPAL_VDD_LAB_TRACE"] if trace else []) + (["-dPAL_VDD_LAB_COM2"] if com2 else []) + ["-dPAL_VDD_BOARD_"+("ET4K" if board=="et4k" else "VGA"), "-fo="+obj, source]
        else:
            command = ["wasm", "-q", "-fo="+obj, source]
        objects.append(obj)
        commands.append((command, obj))
    stem = base + ("/PALGRAW" if private else "/PALVRAW")
    raw = stem + ".386"
    rsp = stem + ".LNK"
    link = "\n".join(["system win_vxd", "option nodefaultlibs", "option quiet",
                      "option map="+stem+".MAP", "name "+raw] +
                     ["file "+p for p in objects] +
                     ["export VDD_DDB.1",
                      "segment class 'CODE' preload resident nondiscardable",
                      "segment class 'DATA' preload resident nondiscardable", ""])
    return commands, raw, rsp, link


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--board", required=True, choices=("vga", "et4k"))
    parser.add_argument("--update-service", help="actual ordinal 0Dh ASM under source tree")
    parser.add_argument("--private-guest-lab", action="store_true",
                        help="raw link for one private guest, never install")
    parser.add_argument("--system-only-lab", action="store_true",
                        help="link the system-only full-screen ordinal 0Dh lab entry")
    parser.add_argument("--trace-isabugger", action="store_true",
                        help="explicit lab-only 86Box debug-card trace")
    parser.add_argument("--trace-com2", action="store_true", help="capture startup to a dedicated emulator COM2")
    parser.add_argument("--list", action="store_true", help="list resident sources and service role; no build")
    args = parser.parse_args()
    if args.private_guest_lab and (args.system_only_lab or args.update_service or args.trace_isabugger):
        parser.error("private guest lab is a separate untraced raw link")
    if args.list:
        for path in resident_sources(args.board):
            print(path)
        if args.private_guest_lab:
            print(LAB_UPDATE)
            print(GUEST_CLOCK)
            print(GUEST_PAGE)
            print("Selected one private guest, raw only")
            return
        print("Selected concrete system-only platform")
        print("REQUIRED: actual ordinal 0Dh ASM, or explicit --system-only-lab (full-screen only)")
        return
    if args.system_only_lab and args.update_service:
        parser.error("select either actual update service or system-only lab entry")
    if not args.private_guest_lab and not args.system_only_lab and not args.update_service:
        parser.error("real --update-service ASM or explicit --system-only-lab required; no raw link attempted")
    if args.trace_com2 and not args.trace_isabugger:
        parser.error("--trace-com2 requires --trace-isabugger")
    if args.trace_isabugger and not args.system_only_lab:
        parser.error("--trace-isabugger requires --system-only-lab")
    update=LAB_UPDATE if args.system_only_lab or args.private_guest_lab else args.update_service
    p=Path(update)
    if (p.is_absolute() or ".." in p.parts or p.suffix!=".asm" or
            not (ROOT/p).is_file() or update in resident_sources(args.board) or update in (GUEST_CLOCK,GUEST_PAGE) or
            (not args.system_only_lab and not args.private_guest_lab and update==LAB_UPDATE)):
        parser.error("invalid or duplicate provider source: "+update)
    if not os.environ.get("WATCOM") or any(not shutil.which(t) for t in ("wcc386","wasm","wlink")):
        parser.error("Open Watcom environment and wcc386/wasm/wlink are required")
    commands, raw, rsp, link = plan(args.board, update, args.trace_isabugger, args.trace_com2, args.private_guest_lab)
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
