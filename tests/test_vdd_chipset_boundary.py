#!/usr/bin/env python3
"""Compile/link generic VDD + base VGA alone, without chipset sources/headers.

This is a host relocatable link, not the native VxD/DDB build. Undefined
native assembly/platform entry points are expected; new chipset-specific
dependencies, even forward-declared ones, are not.
"""
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
recipe = (root / "makefiles/Makefile.videoregisters").read_text()
sources = re.search(r"^SRC = (.+)$", recipe, re.M).group(1).split()
sources = [x for x in sources if x.startswith(
    ("common/", "windows/win31/vxd/", "hardware/vga_planar/"))]
sources=[x for x in sources if not x.endswith("pal_vdd_board_et4k.c")]
assert "windows/win31/vxd/pal_vdd_context.c" in sources
assert "hardware/vga_planar/vga_owner_map.c" in sources
assert "hardware/vga_planar/vga_guest_profile.c" in sources
assert "hardware/vga_planar/vga_context.c" in sources
sources.append("windows/win31/vxd/pal_v86_native.c")
assert len(sources) == len(set(sources))
cc = shlex.split(os.environ.get("CC", "cc"))
opts = ["-std=c89", "-O2", "-Wall", "-Wextra", "-Werror", "-pedantic",
        "-Iinclude", "-Iwindows/win31/vxd", "-Ihardware/vga_planar"]
# Source audit additionally catches an accidental board enum switch or
# hard-coded Tseng register in the platform/ordinary VGA map interface.
for source in ("windows/win31/vxd/pal_vdd_context.c",
               "windows/win31/vxd/pal_vdd_context.h",
               "hardware/vga_planar/vga_owner_map.c",
               "hardware/vga_planar/vga_owner_map.h"):
    content = (root / source).read_text()
    assert not re.search(r"\b(?:ET4K_|et4k_|PAL_VGA_QUALIFIED_86BOX_ET4K|0x3cd)", content, re.I), source
with tempfile.TemporaryDirectory(prefix="pal-vdd-base-link-") as tmp:
    objects = []
    for n, source in enumerate(sources):
        obj = str(Path(tmp) / f"{n}.o")
        subprocess.run(cc + opts + ["-c", source, "-o", obj], cwd=root, check=True)
        objects.append(obj)
    out = str(Path(tmp) / "vdd.o")
    subprocess.run(cc + ["-r"] + objects + ["-o", out], cwd=root, check=True)
    undefined = subprocess.check_output(["nm", "-u", out], text=True)
    # The platform assembly entry points and selected resident objects
    # remain external until the actual DDB link. All shared C and
    # board-specific symbols must either resolve or be absent.
    externals = {line.split()[-1] for line in undefined.splitlines() if line.strip()}
    permitted = {
        "_GLOBAL_OFFSET_TABLE_", "memcpy", "memset", "memcmp", "memmove",
        "__stack_chk_fail", "__stack_chk_fail_local",
        "pal_vdd_control_context", "pal_vdd_io_context", "pal_vdd_switch_context",
    }
    # The resident link graph separately includes the native assembly.
    # Keep the C-only exception list exact.
    native = {
        "pal_vdd_add_instance", "pal_vdd_instance_byte",  # palvinst.asm
        "pal_display_queue", "pal_display_send", "pal_timer_arm", "pal_timer_cancel",
        "pal_poll_install", "pal_poll_lock", "pal_poll_unlock",
        "pal_vdd_os_map_resident_a000", "pal_vdd_os_map_resident_b800", "pal_vdd_os_in8", "pal_vdd_os_out8",
        "pal_vdd_os_out16", "pal_vdd_os_read8s", "pal_vdd_os_write8s",
        "pal_vdd_os_close_v86", "pal_vdd_os_trap_local", "pal_vdd_os_v86_ptes",
        "pal_vdd_os_map_owner_page", "pal_vdd_os_client_pte", "pal_vdd_os_schedule_switch",
        "pal_vdd_os_cancel_switch", "pal_vdd_os_query", "pal_vdd_os_version",
        "pal_vdd_os_system", "pal_vdd_os_enable_global", "pal_vdd_os_assign",
        "pal_vdd_os_install_port", "pal_vdd_os_hook_page", "pal_vdd_sched_current",
        "pal_vdd_sched_reentry", "pal_vdd_sched_next", "pal_vdd_sched_critical",
    }
    unexpected = externals - permitted - native
    # Check exact linker output: allow no unenumerated symbol.
    assert not unexpected, (unexpected, undefined)
print("PASS: generic VDD and common VGA relocatable link without any chipset header/source or unresolved chipset symbol")
