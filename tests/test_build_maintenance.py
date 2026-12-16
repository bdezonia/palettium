#!/usr/bin/env python3
"""Regression guard for the Win16 link recipe and project-wide make clean."""
import pathlib
import os
import re
import shutil
import subprocess
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]


def check_win16_recipe():
    script = (ROOT / "windows/win31/build-palddi.sh").read_text()
    source_match = re.search(r"SOURCES='([^']+)'", script, re.S)
    assert source_match, "missing Win16 SOURCES list"
    sources = source_match.group(1).split()
    assert "hardware/tseng/et4000ax/et4k.c" in sources, "ET4000 backend not linked"
    for source in ("hardware/vga_planar/planar4.c",
                   "hardware/vga_planar/vga_palette.c",
                   "hardware/vga_planar/vga_planar_hw.c",
                   "windows/win31/pal_ddi_objects.c",
                   "windows/win31/pal_display_format.c",
                   "common/rg_color.c", "common/rg_fixed16.c"):
        assert source in sources, "native fixed16 dependency missing: " + source
    assert "windows/win31/pal_planar_screen.c" not in sources, "duplicate staged screen host linked"
    assert "windows/win31/pal_et4k_session.c" in sources, "session missing"
    assert "windows/win31/pal_et4k_win16.c" in sources, "Win16 adapter missing"
    assert "option modname=DISPLAY" in script
    assert "option modname=$NAME" not in script
    assert 'python3 tools/check_win31_modname.py "$OUTPUT"' in script
    assert 'python3 tools/check_win31_imports.py "$OUTPUT"' in script
    bridge = (ROOT / "windows/win31/pal_et4k_win16.c").read_text()
    assert "#pragma aux pal_win16_bios_int10" in bridge
    assert '"int 10h"' in bridge
    assert "#if defined(__WATCOMC__) && !defined(__386__)" in bridge
    assert "windows/win31/pal_vdd.c" in sources, "Win3.x VDD policy not linked"
    assert "windows/win31/pal_font16.c" in sources
    assert "windows/win31/pal_ddi_bind.c" in sources
    assert "windows/win31/pal_ddi_output.c" in sources
    assert "windows/win31/pal_planar_bitmap.c" in sources
    assert "common/rg_gdi_text.c" in sources
    assert "common/rg_cursor.c" in sources
    assert "windows/win31/pal_cursor16.c" in sources
    assert "windows/win31/pal_boottrace.c" in sources
    assert "PAL_TRIAL_TRACE:-1" in script and "-dPAL_WIN31_BOOTTRACE" in script
    assert "TRACE_OPTION=" in script
    assert "PAL_PD_DISPLAY_TYPE 0x2000u" in (
        ROOT / "windows/win31/pal_pdevice.h").read_text()
    assert "pd->type = PAL_PD_DISPLAY_TYPE" in (
        ROOT / "windows/win31/pal_pdevice.c").read_text()
    for export in ("Control.3", "EnumDFonts.6", "EnumObj.7",
                   "GetCharWidth.15", "DeviceBitmap.16",
                   "FastBorder.17", "SetAttribute.18",
                   "Inquire.101", "SetCursor.102", "MoveCursor.103", "CheckCursor.104", "UserRepaintDisable.500"):
        assert "export " + export in script, "missing cursor DDI " + export
    assert (ROOT / "windows/win31/build-paltrial.sh").is_file()
    assert 'TRIAL_OPTION=-dPAL_WIN31_TRIAL_MODE' in script
    assert '"name tests/exes/$NAME.DRV"' in script
    assert 'wdump -x "$OUTPUT" > "tests/exes/$NAME.exports.txt"' in script
    assert 'NAME=PALSTAGE' in script and 'NAME=PALTRIAL' in script
    win16_entry = (ROOT / "windows/win31/palddi.c").read_text()
    assert win16_entry.count("pal_win16_et4k_profile_plan(&plan)") >= 2, (
        "GDI style-1 must use configured VRAM/VDD plan")
    assert "style != 1u" in win16_entry, "stage-only Enable(style=0) gate lost"
    assert "DWORD FAR PASCAL ExtTextOut" in win16_entry
    assert "DWORD FAR PASCAL StrBlt" in win16_entry
    assert "void FAR PASCAL MoveCursor" in win16_entry
    assert "void FAR PASCAL CheckCursor" in win16_entry
    assert "pal_win16_install_ready()) return 0" in win16_entry, (
        "mandatory DDI installation gate removed")
    assert '#ifdef PAL_WIN31_TRIAL_MODE' in win16_entry
    assert 'pal_win31_trial_permitted(' in win16_entry
    assert '"TrialEnable",0' in win16_entry and '"VRAMKiB",0' in win16_entry
    assert 'windows/win31/pal_trial_gate.c' in sources
    assert '#else\n    return 0;\n#endif' in win16_entry
    assert "pal_et4k_session_start_published(&pal_native_session" in win16_entry, (
        "native transaction no longer integrated into Win16 Enable path")
    assert "pal_screen_host_stop(&pal_native_session.host)" in win16_entry, (
        "Win16 Disable no longer releases the native session")
    assert "pal_win16_publish_host" in win16_entry and \
           "pal_screen_host_gdi_snapshot(host,token,&image)" in win16_entry, (           "Win16 GDI-owned PDEVICE must publish through checked snapshot")
    assert "pal_win16_bind_host" not in win16_entry, (           "unchecked device host binding must not be restored")
    # Cursor DDI must protect BOTH the publisher and the consumer of the
    # two-word coordinate pair using the Win3.x DDK critical convention.
    cursor = (ROOT / "windows/win31/pal_cursor16.c").read_text()
    assert "#pragma aux pal_irq_publish" in cursor
    assert "#pragma aux pal_irq_consume" in cursor
    assert cursor.count('"pushf"') == 2 and cursor.count('"cli"') == 2
    assert cursor.count("0xeb 0x01 0xcf 0x0e 0xe8 0xfb 0xff") == 2
    assert '"sti"' not in cursor and "s->writing" not in cursor
    assert '"xchg ax,[si]"' in cursor and "pal_irq_claim(&s->composing)" in cursor
    assert "s->composing=0" in cursor
    loader = (ROOT / "windows/win31/palload.c").read_text()
    assert 'LoadLibrary("C:\\\\PALTEST\\\\PALSTAGE.DRV")' in loader
    assert 'GetProcAddress(module,"ENABLE")' in loader
    assert '(*enable)((LPVOID)&pal_gdi_guard[8],1u,' in loader
    assert '(*enable)((LPVOID)&pal_gdi_guard[8],0u,' not in loader
    assert 'Enable(style=0)' in loader  # explicit refusal in instructions
    assert 'SetCursor(' not in loader and 'int86(' not in loader
    assert (ROOT / "windows/win31/build-palload.sh").is_file()
    adapter = (ROOT / "windows/win31/pal_et4k_win16.c").read_text()
    assert 'GetPrivateProfileInt("Palettium","VRAMKiB"' in adapter
    assert 'GetWinFlags() & 0x0020u' in adapter, (
        "raw CRTC read missing enhanced-mode safety gate")
    assert len(sources) == len(set(sources)), "duplicate linked source"
    stems = [pathlib.Path(x).stem for x in sources]
    assert len(stems) == len(set(stems)), "Win16 object filename collision"

    # Exactly the include switches that the actual wcc invocation receives.
    command = re.search(r"\bwcc -bt=windows .*?\n\s*test -s", script, re.S)
    assert command, "Win16 compiler invocation not found"
    assert re.search(r"\s-ml\s", command.group()), "Win16 large-code model required"
    assert not re.search(r"\s-m[cs]\s", command.group()), "near code model restored"
    assert "option packcode=48k" in script
    assert "option farcalls" in script
    assert "MIN_CODE_FREE=8192" in script and "--large-model --min-free $MIN_CODE_FREE" in script
    assert "segment type code fixed preload" in script
    assert "segment type data fixed preload" in script
    assert 'python3 tools/check_win31_resident.py "$OUTPUT" --min-code-free "$MIN_CODE_FREE"' in script
    assert "#pragma code_seg" not in win16_entry
    assert "PAL_COLD_FAR" not in win16_entry and "PAL_DIAG_FAR" not in win16_entry
    assert re.search(r"\bwcc\b[^\n]*\s-s\s", command.group()), (
        "Win16 display driver must not link the default __STK/USER "
        "MessageBox overflow runtime; see v0047 handoff")
    include_dirs = [ROOT / p for p in re.findall(r"-i=([\w./-]+)", command.group())]
    assert ROOT / "hardware/tseng/et4000ax" in include_dirs
    assert ROOT / "windows/win31" in include_dirs
    assert ROOT / "include" in include_dirs

    examined = set()

    def examine(file):
        if file in examined:
            return
        examined.add(file)
        assert file.is_file(), "missing Win16 source/header: " + str(file)
        for header in re.findall(r'^\s*#\s*include\s*"([^"]+)"', file.read_text(), re.M):
            candidates = [file.parent / header] + [d / header for d in include_dirs]
            found = next((x for x in candidates if x.is_file()), None)
            assert found is not None, "unresolved include {} from {}".format(header, file)
            examine(found.resolve())

    for source in sources:
        examine((ROOT / source).resolve())


def check_driver_names():
    script = ROOT / "tools/driver-name.sh"
    expected = {
        "ET4K": ("PET4K31", "PET4K3W", "PET4K95", "PET4K98"),
        "S3T64": ("PS3T6431", "PS3T643W", "PS3T6495", "PS3T6498"),
    }
    names = set()
    for hardware, outputs in expected.items():
        for os_id, target in zip(("31", "3W", "95", "98"), outputs):
            name = subprocess.check_output(["sh", str(script), hardware, os_id],
                                           text=True).strip()
            assert name == target and len(name) <= 8 and name not in names
            names.add(name)
    for args in [(), ("ET4K",), ("ET4K","31","extra"), ("","31"),
                 ("S3TRIO","31"), ("et4k","31"), ("ET/4K","31"),
                 ("ET.4K","31"), ("ET4K","311"), ("ET4K","NT")]:
        p = subprocess.run(["sh", str(script), *args], capture_output=True)
        assert p.returncode != 0 and not p.stdout
    build = (ROOT / "windows/win31/build-palddi.sh").read_text()
    complete = (ROOT / "tools/build-palwin31-complete.sh").read_text()
    assert "NAME=$(sh tools/driver-name.sh ET4K 31)" in build
    assert "NAME=$(sh tools/driver-name.sh S3T64 31)" in build
    assert 'NAME=$(sh tools/driver-name.sh "$TARGET" 31)' in complete
    assert 'TARGET=${2:-ET4K}' in complete
    assert 'PAL_S3_BUILD=1 sh windows/win31/build-palddi.sh' in complete
    assert 'hardware/s3/trio64/s3trio.c hardware/s3/trio64/s3engine.c windows/win31/pal_s3_session.c' in build
    assert '-dPAL_WIN31_S3 -dPAL_WIN31_TRIAL_MODE' in build
    for text in (build, complete):
        assert 'OUTPUT="tests/exes/$NAME.DRV"' in text
        assert "PALWIN31.DRV" not in text and "NAME=PALWIN31" not in text
    assert "option modname=DISPLAY" in build
    assert "HAS_HOOK=1" in build and "HAS_REPAINT=1" in build
    assert 'if [ "$HAS_HOOK" = 1 ]; then' in build
    assert 'if [ "$HAS_REPAINT" = 1 ]; then' in build
    assert 'wrc -q -bt=windows tests/exes/PALBOOT.res "$OUTPUT"' in complete
    assert 'check_win31_imports.py "$OUTPUT"' in complete
    assert 'check_win31_resident.py "$OUTPUT"' in complete
    print("PASS: 8.3 target names, all eight platform combinations, invalid IDs and single build/resource identity")


def check_win16_probe_recipe():
    # The DLL-specific driver invocation is identical to the working
    # PALCAP/PALDEV/PALBMP recipe family. Test the real wrapper with
    # inert tools; this cannot qualify the actual Watcom startup/link.
    with tempfile.TemporaryDirectory(prefix="pal-probe-build-") as temp:
        base = pathlib.Path(temp)
        win = base / "windows/win31"
        win.mkdir(parents=True)
        (base / "include").mkdir()
        for rel in ("windows/win31/build-win16.sh", "windows/win31/Makefile",
                    "windows/win31/palprobe.c", "include/rgfx.h"):
            shutil.copyfile(ROOT / rel, base / rel)
        bindir = base / "bin"
        bindir.mkdir()
        wcl = bindir / "wcl"
        wcl.write_text('''#!/bin/sh
set -eu
test "$*" = "-bt=windows -mc -bd -zu -zq -l=windows_dll -i=../../include -fe=PALPROBE.DLL palprobe.c"
test -s ../../include/rgfx.h
grep -q "FAR PASCAL __export PalettiumAbiProbe" palprobe.c
printf fresh > PALPROBE.DLL
test "${PAL_TEST_WCL_FAIL:-0}" = 0
''')
        wdump = bindir / "wdump"
        wdump.write_text('''#!/bin/sh
set -eu
test "$*" = "-x PALPROBE.DLL"
test "$(cat PALPROBE.DLL)" = fresh
test "${PAL_TEST_WDUMP_FAIL:-0}" = 0
if [ "${PAL_TEST_WRONG_EXPORT:-0}" = 1 ]; then
    echo "OTHER_EXPORT @1"
else
    echo "PALETTIUMABIPROBE @1"
fi
''')
        wcl.chmod(0o755)
        wdump.chmod(0o755)
        env = dict(os.environ, PATH=str(bindir)+os.pathsep+os.environ["PATH"],
                   WATCOM=str(base))
        cmd = ["sh", str(win/"build-win16.sh")]
        out = win/"PALPROBE.DLL"
        exports = win/"PALPROBE.EXPORTS.txt"
        for fault in ("PAL_TEST_WCL_FAIL", "PAL_TEST_WDUMP_FAIL",
                      "PAL_TEST_WRONG_EXPORT"):
            out.write_text("old DLL")
            exports.write_text("PALETTIUMABIPROBE old export")
            result = subprocess.run(cmd, cwd=base, env=dict(env, **{fault:"1"}),
                                    capture_output=True)
            assert result.returncode and not out.exists() and not exports.exists()
        result = subprocess.run(cmd, cwd=base, env=env, capture_output=True, check=True)
        assert out.read_text()=="fresh" and "PALETTIUMABIPROBE" in exports.read_text()
        assert b"PASS: PALPROBE" in result.stdout
        out.unlink()
        # Historical subdirectory make target delegates to the same recipe.
        subprocess.run(["make", "-C", str(win), "all"], env=env, check=True,
                       capture_output=True)
        assert out.read_text()=="fresh"
        subprocess.run(["make", "-C", str(win), "clean"], env=env, check=True,
                       capture_output=True)
        assert not out.exists() and not exports.exists()
    print("PASS: Win16 PALPROBE canonical DLL compile/link/export wrapper, both entry points and fault cleanup (mock tools)")


def check_full_clean():
    with tempfile.TemporaryDirectory(prefix="pal-clean-") as temp:
        base = pathlib.Path(temp)
        (base / "makefiles").mkdir()
        shutil.copyfile(ROOT / "makefiles/Makefile", base / "makefiles/Makefile")
        generated = [
            "tests/exes/raster-test", "tests/exes/win31-native-test",
            "tests/exes/PALSTAGE.DRV", "tests/exes/PALSTAGE.generated.lnk",
            "tests/exes/PET4K31.DRV", "tests/exes/PET4K31.map",
            "tests/exes/PET4K31.generated.lnk", "tests/exes/PET4K31.exports.txt",
            "tests/exes/PALDIAG.EXE", "tests/exes/paldiag-host-test",
            "tests/exes/PALLOAD.EXE", "tests/exes/palload-host-test",
            "tests/exes/et4k-test", "tests/exes/raster-demo.ppm",
            "tests/exes/win31-boottrace-test",
            "build/dos/ET4KTEST.EXE", "build/other/temporary.obj",
            "windows/win31/PALCORE.DLL", "windows/win31/PALDEV.EXPORTS.txt",
            "windows/win31/PALPROBE.OBJ", "windows/win31/pal_bitmap.obj",
            "windows/win31/PALTEST.EXE", "rgfx.obj", "et4k_demo.OBJ",
        ]
        retained = [
            "windows/win31/PALPROBE.LNK", "windows/win31/palddi.c",
            "windows/win31/README.md", "README.md", "tests/test_kept.c",
            "makefiles/Makefile", "makefiles/Makefile.kept",
            "checksums/CHECKSUMS-v0076.sha256", "patch-notes/PATCH-v0076.txt",
        ]
        for rel in generated + retained:
            path = base / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            if not path.exists():
                path.write_text("test fixture\n")
        for _ in range(2):  # clean must be idempotent
            subprocess.run(["make", "-f", "makefiles/Makefile", "clean"], cwd=base, check=True,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        for rel in generated:
            assert not (base / rel).exists(), "not cleaned: " + rel
        assert not (base / "tests/exes").exists()
        assert not (base / "build").exists()
        for rel in retained:
            assert (base / rel).is_file(), "source deleted by clean: " + rel


if __name__ == "__main__":
    check_win16_recipe()
    check_driver_names()
    check_win16_probe_recipe()
    check_full_clean()
    print("PASS: Win16 ET4000 includes/link list; global clean clears all outputs and preserves sources")
