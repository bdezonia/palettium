#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Host-only tests for the native master build; no Watcom binaries needed."""
import contextlib
import io
import os
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/"tools"))
import build_native_all as native


def inventory():
    jobs = native.plan(ROOT)
    builds = native.native_recipes()
    scripts = {"tools/build-palwin31-complete.sh"}
    for p in ("dos", "windows/win31", "windows/win31/vxd"):
        scripts.update(str(s.relative_to(ROOT)) for s in (ROOT/p).glob("build-*.sh"))
    covered = {j.command[1] for j in builds}
    covered.update(path for j in builds for path in j.includes)
    assert scripts == covered, (scripts-covered, covered-scripts)
    outputs = [o for j in jobs for o in j.outputs]
    assert len(outputs) == len(set(outputs))
    assert {"tests/exes/PET4K31.DRV", "tests/exes/PS3T6431.DRV",
            "build/vxd/PALBACK.386", "build/dos/PALBACK.EXE",
            "build/vxd/PALDISP.386", "build/dos/PALDISP.EXE"} <= set(outputs)
    for j in builds:
        assert j.command[0]=="sh" and "--donor" not in j.command
    compile_jobs = jobs[len(builds):]
    shared = {str(p.relative_to(ROOT)) for d in ("common", "hardware")
              for p in (ROOT/d).rglob("*.c")}
    by_cc = {cc: {j.command[-1] for j in compile_jobs if j.command[0]==cc}
             for cc in ("wcc", "wcc386")}
    assert shared == by_cc["wcc"] & by_cc["wcc386"]
    assert by_cc["wcc"]-shared == set(native.WIN16_STAGED)
    assert by_cc["wcc386"]-shared == {
        str(p.relative_to(ROOT)) for p in (ROOT/"windows/win31/vxd").rglob("*.c")}
    profiles=[j for j in compile_jobs if j.command[-1].endswith("/pal_vdd_platform_native.c")]
    assert len(profiles)==2 and {v for j in profiles for v in j.command if v.startswith("-dPAL_VDD_BOARD_")}=={"-dPAL_VDD_BOARD_VGA","-dPAL_VDD_BOARD_ET4K"}
    asm_jobs = [j for j in compile_jobs if j.command[0]=="wasm"]
    assert {j.command[-1] for j in asm_jobs if "/16/" in j.outputs[0]} == set(native.WIN16_ASM_STAGED)
    assert {j.command[-1] for j in asm_jobs if "/32/" in j.outputs[0]} == set(native.VXD_ASM_STAGED)
    assert len(asm_jobs)==len(native.WIN16_ASM_STAGED)+len(native.VXD_ASM_STAGED)
    for j in compile_jobs:
        assert j.outputs[0].startswith("build/native-check/")
        assert j.outputs[0].endswith(".obj")
        assert "-fo="+j.outputs[0] in j.command
    for name in ("vga_vm_storage_seed", "vga_vm_storage_publish"):
        assert "hardware/vga_planar/"+name+".c" in shared
    # All currently maintained Win16 C translation units are either
    # in a real existing driver/diagnostic recipe or explicitly staged.
    win16_linked = set()
    for path in scripts:
        if path.startswith("windows/win31/") and "/vxd/" not in path:
            win16_linked.update(re.findall(r"\b(pal\w+\.c)\b", (ROOT/path).read_text()))
    win16_sources = {p.name for p in (ROOT/"windows/win31").glob("*.c")}
    assert win16_sources == win16_linked | {Path(p).name for p in native.WIN16_STAGED}
    # All DOS diagnostic translation units appear in a native recipe.
    dos_linked = set()
    for job in builds:
        if any(output.startswith("build/dos/") for output in job.outputs):
            for path in (job.command[1], *job.includes):
                dos_linked.update(re.findall(r"\bdos/(\w+\.c)\b", (ROOT/path).read_text()))
    assert dos_linked == {p.name for p in (ROOT/"dos").glob("*.c")}
    assert "-mf" in native.FLAGS32 and "-ei" in native.FLAGS32
    assert "-ml" in native.FLAGS16 and "-bt=windows" in native.FLAGS16
    no_tools = native.preflight(jobs, ROOT, {})
    assert any("WATCOM" in p for p in no_tools)
    assert any("wcc386" in p for p in no_tools)
    repeated = native.preflight(jobs+[jobs[0]], ROOT, {})
    assert any("duplicate output" in p for p in repeated)
    result = subprocess.run([sys.executable, str(ROOT/"tools/build_native_all.py"), "--list"],
                            cwd=ROOT, capture_output=True, text=True, check=True)
    assert "no tools invoked" in result.stdout and "compile 32-bit hardware/vga_planar/vga_vm_storage_seed.c" in result.stdout
    print("PASS: native master inventory covers all recipes, shared 16/32-bit code, staged Win16 and flat VxD sources")


def mock_full_plan():
    # Run the actual complete orchestration with stand-in tools/recipes.
    # This checks sequencing, output identities and parent directories;
    # it is NOT a native compiler/packer qualification.
    jobs = native.plan(ROOT)
    with tempfile.TemporaryDirectory(prefix="pal-native-plan-") as tmp:
        root = Path(tmp)
        binpath = root/"bin"
        binpath.mkdir()
        # The wrappers do not run real linkers in this test; mark their
        # output so a stale old file cannot satisfy a successful build.
        recipes = {}
        for j in jobs:
            if j.command[0] == "sh":
                recipes.setdefault(j.command[1], []).append(j)
                for nested in j.includes:
                    p = root/nested
                    p.parent.mkdir(parents=True, exist_ok=True)
                    p.touch()
            else:
                p = root/j.command[-1]
                p.parent.mkdir(parents=True, exist_ok=True)
                p.touch()
        for path, variants in recipes.items():
            p = root/path
            p.parent.mkdir(parents=True, exist_ok=True)
            lines = ["#!/bin/sh", "set -eu", 'test -z "${PAL_S3_BUILD+x}"']
            if len(variants)>1:
                lines.append('case "$1" in')
            for j in variants:
                if len(variants)>1:
                    lines.append(j.command[2]+")")
                for output in j.outputs:
                    lines.append("printf rebuilt > "+shlex.quote(output))
                if len(variants)>1:
                    lines.append(";;")
            if len(variants)>1:
                lines.extend(["*) exit 8;;", "esac"])
            p.write_text("\n".join(lines)+"\n")
        cc = """#!/bin/sh
set -eu
for arg do
    case "$arg" in
        -fo=*) printf compiled > "${arg#-fo=}"; exit 0;;
    esac
done
exit 9
"""
        for name in native.REQUIRED:
            if name in ("sh", "python3"):
                continue
            p = binpath/name
            p.write_text(cc)
            p.chmod(0o755)
        env = dict(os.environ, PATH=str(binpath)+os.pathsep+os.environ["PATH"],
                   WATCOM=str(root), PAL_S3_BUILD="1", PAL_UNIFIED_BUILD="1")
        env = native.clean_environment(env)
        assert all(flag not in env for flag in native.VARIANT_FLAGS)
        assert not native.preflight(jobs, root, env)
        with contextlib.redirect_stdout(io.StringIO()) as capture:
            assert native.execute(jobs, root, env)==0
        assert "0 failed" in capture.getvalue()
        for j in jobs:
            for output in j.outputs:
                assert (root/output).read_text()==("rebuilt" if j.command[0]=="sh" else "compiled")
        log = (root/native.LOG).read_text()
        assert log.count("\nPASS\n")==len(jobs)
        assert "hardware/vga_planar/vga_vm_storage_seed.c" in log
        # An added native recipe cannot silently escape native-all.
        (root/"dos/build-new.sh").touch()
        assert any("unclassified native recipe" in i
                   for i in native.preflight(jobs, root, env))
    print("PASS: complete Watcom build plan under mock tools, serialized recipes, fresh outputs and full log")


def failure_paths():
    with tempfile.TemporaryDirectory(prefix="pal-native-fail-") as tmp:
        root = Path(tmp)
        # A failing recipe can create a plausible artifact, and a success
        # can fail to create one; neither is allowed to leave a final file.
        steps = [
            native.Job("compiler failed", ("sh", "-c", "echo error; echo partial > a.obj; exit 2"), ("a.obj",)),
            native.Job("did not rebuild", ("sh", "-c", "exit 0"), ("b.obj",)),
            native.Job("empty artifact", ("sh", "-c", ": > c.obj"), ("c.obj",)),
            native.Job("independent success", ("sh", "-c", "echo fresh > d.obj"), ("d.obj",)),
        ]
        for step in steps:
            for path in step.outputs:
                (root/path).write_text("old")
        with contextlib.redirect_stdout(io.StringIO()) as capture:
            assert native.execute(steps, root, os.environ)==1
        assert "1 passed, 3 failed, 4 jobs" in capture.getvalue()
        assert "error" in (root/native.LOG).read_text()
        assert not any((root/p).exists() for p in ("a.obj", "b.obj", "c.obj"))
        assert (root/"d.obj").read_text()=="fresh\n"
    print("PASS: native master reports failures, removes stale/partial/empty products, continues independent jobs")


def make_entry():
    for make in (["make", "-n"], ["make", "-f", "makefiles/Makefile", "-n"]):
        result = subprocess.run(make + ["native-all", "native-list"], cwd=ROOT,
                                capture_output=True, text=True, check=True)
        assert "python3 tools/build_native_all.py\n" in result.stdout
        assert "python3 tools/build_native_all.py --list" in result.stdout
    # Sequential recipe, not parallel prerequisites. Invocations retain
    # explicit -f for users with the existing subdirectory Makefile.
    src = (ROOT/"makefiles/Makefile").read_text()
    assert "check-all:\n\t+$(MAKE) -f makefiles/Makefile test-all\n\t+$(MAKE) -f makefiles/Makefile native-all" in src
    print("PASS: root make entry points and old -f compatibility, sequential check-all")


if __name__ == "__main__":
    inventory()
    mock_full_plan()
    failure_paths()
    make_entry()
