#!/usr/bin/env python3
"""Host relocatable link audit of S3 Windows source selection.
This is not a Win16 ABI, NE or native Watcom test."""
import os
import pathlib
import re
import shlex
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parents[1]
recipe = (root / "windows/win31/build-palddi.sh").read_text()
base = re.search(r"SOURCES='([^']+)'", recipe).group(1)
# Evaluate the real source-selection fragment without invoking Watcom.
branch = recipe.split('if [ "${PAL_S3_BUILD:-0}" = 1 ]; then\n', 1)[1]
branch = branch.split('elif [', 1)[0]
commands = "SOURCES=" + shlex.quote(base) + "\n" + branch + '\nprintf "%s\\n" "$SOURCES"'
sources = subprocess.check_output(["sh", "-ec", commands], cwd=root,
                                  text=True).split()
assert "hardware/s3/trio64/s3trio.c" in sources
assert "windows/win31/pal_s3_session.c" in sources
assert "windows/win31/pal_s3_vdd.c" in sources
assert "windows/win31/pal_screen_backing.c" in sources
assert "HAS_S3_VDD=1" in branch and "HAS_HOOK=1" in branch
assert "windows/win31/pal_s3_vdd_abi.asm" in recipe
assert "-dPAL_S3_VDD" in recipe
assert "hardware/s3/trio64/s3engine.c" in sources
assert not any(x.startswith(("hardware/tseng/", "hardware/vga_planar/"))
               or x.endswith("pal_et4k_session.c") for x in sources)
assert len(sources) == len(set(sources))
cc = shlex.split(os.environ.get("CC", "cc"))
opts = ["-std=c89", "-O2", "-DPAL_WIN31_S3", "-DPAL_WIN31_TRIAL_MODE",
        "-DPAL_WIN31_BOOTTRACE", "-Iinclude", "-Iwindows/win31",
        "-Ihardware/s3/trio64", "-Ihardware/tseng/et4000ax", "-Ihardware/vga_planar",
        "-Itests/win16_stubs", "-Itests/dos_stubs", "-include",
        "tests/win16_stubs/driver_syntax.h"]
with tempfile.TemporaryDirectory(prefix="pal-s3-link-") as tmp:
    objs = []
    for source in sources:
        obj = str(pathlib.Path(tmp) / (pathlib.Path(source).stem + ".o"))
        subprocess.run(cc + opts + ["-c", source, "-o", obj], cwd=root, check=True)
        objs.append(obj)
    out = str(pathlib.Path(tmp) / "driver.o")
    subprocess.run(cc + ["-r"] + objs + ["-o", out], cwd=root, check=True)
    undefined = subprocess.check_output(["nm", "-u", out], text=True)
    # paldiag_test_mk_fp is the intentionally undefined host FAR-pointer stub.
    assert not re.search(r"\b(?:pal_|rg_|et4k_|s3trio_)\w+", undefined), undefined
print("PASS: S3 production source selection and host relocatable link, no unresolved Palettium symbols")
