#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Build all checked-in native recipes, then compile shared/unlinked C.

Run from anywhere; only local build products are affected. The individual
recipes retain their flags, linker scripts, packers and binary audits.
No donor, native execution, installation, or implicit toolchain discovery.
"""
import argparse
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
from dataclasses import dataclass

ROOT = Path(__file__).resolve().parents[1]
REQUIRED = ("sh", "wcc", "wcc386", "wcl", "wlink", "wasm", "wrc", "wdump", "python3")
LOG = "build/native-check/NATIVE.LOG"
# A manually selected standalone driver variant must not leak into the
# master build. Never change the caller's Watcom environment or PATH.
VARIANT_FLAGS = (
    "PAL_S3_BUILD", "PAL_UNIFIED_BUILD", "PAL_ENH_REPAINT_BUILD",
    "PAL_ENH_HOOK_BUILD", "PAL_ENH_STARTUP_BUILD", "PAL_TRIAL_BUILD",
    "PAL_TRIAL_TRACE", "PAL_RESOURCE_ORIGINAL",
)


@dataclass(frozen=True)
class Job:
    label: str
    command: tuple
    outputs: tuple
    # Scripts reached by a wrapper, not built a second time.
    includes: tuple = ()


def script(path, outputs, *args, includes=()):
    return Job("build " + " ".join(outputs), ("sh", path, *args),
               tuple(outputs), tuple(includes))


def native_recipes():
    """Explicit inventory. Never blindly execute newly found shell files."""
    w = "windows/win31/"
    d = "build/dos/"
    v = "build/vxd/"
    x = "tests/exes/"
    jobs = [
        script("tools/build-palwin31-complete.sh", (x+"PET4K31.DRV",),
               "ET4K", includes=(w+"build-palwin31.sh", w+"build-palddi.sh")),
        script("tools/build-palwin31-complete.sh", (x+"PS3T6431.DRV",), "S3T64"),
    ]
    # Historical Win16 controls remain buildable, not install targets.
    for name, output in (
        ("palddi", "PALSTAGE.DRV"), ("paltrial", "PALTRIAL.DRV"),
        ("palx386", "PALX386.DRV"), ("palxhook", "PALXHOOK.DRV"),
        ("palxrpt", "PALXRPT.DRV"), ("paldiag", "PALDIAG.EXE"),
        ("palenh", "PALENH.EXE"), ("palload", "PALLOAD.EXE"),
        ("palpix", "PALPIX.EXE"), ("palvga", "PALVGA.EXE"),
        ("palwatch", "PALWATCH.EXE"),
    ):
        jobs.append(script(w+"build-"+name+".sh", (x+output,)))
    for name, output in (
        ("win16", "PALPROBE.DLL"), ("palcore", "PALCORE.DLL"),
        ("palcap", "PALCAP.DLL"), ("paldev", "PALDEV.DLL"),
        ("palbmp", "PALBMP.DLL"), ("paltest", "PALTEST.EXE"),
    ):
        jobs.append(script(w+"build-"+name+".sh", (w+output,)))
    for name, output in (
        ("et4k", "ET4KTEST.EXE"), ("planar", "PALPLAN.EXE"),
        ("s3trio", "S3TEST.EXE"), ("vctx", "PALVCTX.EXE"),
        ("vmm-query", "PALVMM.EXE"), ("vmm-observe", "PALOBS.EXE"),
        ("vmm-memprobe", "PALMEM.EXE"), ("vmm-backprobe", "PALBACK.EXE"), ("vmm-portprobe", "PALPORT.EXE"), ("vmm-mapprobe", "PALMAP.EXE"), ("vmm-retprobe", "PALRET.EXE"),
    ):
        jobs.append(script("dos/build-"+name+".sh", (d+output,)))
    for name, outputs, nested in (
        ("probe", ("PALPROBE.386",), ()),
        ("sysprobe", ("PALSYSVM.386",), ()),
        ("lifeprobe", ("PALLIFE.386",), ()),
        ("compatprobe", ("PALMARK.386", "PALCOMP.386"), ("markprobe",)),
        ("query32", ("PALQUERY.386", "PALQ32.386"), ("queryprobe",)),
        ("observe", ("PALOBS.386",), ()),
        ("memprobe", ("PALMEM.386",), ()),
        ("backprobe", ("PALBACK.386",), ()),
        ("portprobe", ("PALPORT.386",), ()),
        ("mapprobe", ("PALMAP.386",), ()),
        ("retprobe", ("PALRET.386",), ()),
    ):
        jobs.append(script(w+"vxd/build-"+name+".sh",
                           tuple(v+a for a in outputs),
                           includes=tuple(w+"vxd/build-"+a+".sh" for a in nested)))
    jobs.append(script(w+"vxd/build-display-test.sh",
                       (v+"PALDISP.386", d+"PALDISP.EXE")))
    return jobs


SHARED_INCLUDES = (
    "include", "hardware/vga_planar", "hardware/tseng/et4000ax",
    "hardware/s3/trio64", "hardware/sim_bank",
)
VXD_ASM_STAGED = ("windows/win31/vxd/palvressvc.asm",
                  "windows/win31/vxd/palvddentry.asm",
                  "windows/win31/vxd/palvpublic.asm",
                  "windows/win31/vxd/palvupdstop.asm",
                  "windows/win31/vxd/palclock.asm",
                  "windows/win31/vxd/palb8.asm",
                  "windows/win31/vxd/palvfence.asm",
                  "windows/win31/vxd/palvswitch.asm",
                  "windows/win31/vxd/palvbus.asm")
WIN16_ASM_STAGED = ()
WIN16_STAGED = (
    "windows/win31/pal_ddi_target.c", "windows/win31/pal_planar_screen.c",
)
# Same code/data-model choices as the driver and the newest Win386 probe.
# These are translation-unit checks, NOT runnable binaries or LE audits.
FLAGS16 = ("wcc", "-bt=windows", "-ml", "-bd", "-zu", "-zq", "-s")
FLAGS32 = ("wcc386", "-3", "-mf", "-ecc", "-ei", "-zp4", "-zc",
           "-s", "-zl", "-zq", "-os")


def compile_job(source, bits, extra_includes=(), variant=None):
    obj=Path(source).with_suffix(".obj")
    if variant:
        obj=obj.with_name(obj.stem+"-"+variant.lower()+obj.suffix)
    output = "build/native-check/{}/{}".format(bits, str(obj))
    flags = FLAGS16 if bits == 16 else FLAGS32
    if variant: flags += ("-dPAL_VDD_BOARD_"+variant,)
    inc = tuple("-i="+d for d in SHARED_INCLUDES + extra_includes)
    return Job("compile {}-bit {}".format(bits, source),
               flags + inc + ("-fo="+output, source), (output,))


def plan(root=ROOT):
    jobs = native_recipes()
    shared = sorted(str(p.relative_to(root)) for part in ("common", "hardware")
                    for p in (root/part).rglob("*.c"))
    vxd = sorted(str(p.relative_to(root)) for p in (root/"windows/win31/vxd").rglob("*.c"))
    for source in shared:
        jobs.append(compile_job(source, 16))
        jobs.append(compile_job(source, 32))
    for source in WIN16_STAGED:
        jobs.append(compile_job(source, 16, ("windows/win31",)))
    for source in vxd:
        if source.endswith("/pal_vdd_platform_native.c"):
            for board in ("VGA","ET4K"):
                jobs.append(compile_job(source,32,("windows/win31/vxd",),board))
        else:
            jobs.append(compile_job(source, 32, ("windows/win31/vxd",)))
    for source in WIN16_ASM_STAGED:
        output = "build/native-check/16/{}".format(Path(source).with_suffix(".obj"))
        jobs.append(Job("assemble 16-bit " + source,
                        ("wasm", "-q", "-fo="+output, source), (output,)))
    for source in VXD_ASM_STAGED:
        output = "build/native-check/32/{}".format(Path(source).with_suffix(".obj"))
        jobs.append(Job("assemble 32-bit " + source,
                        ("wasm", "-q", "-fo="+output, source), (output,)))
    return jobs


def recipe_inventory(root):
    """New recipes need an explicit classification before native-all."""
    known = {"tools/build-palwin31-complete.sh"}
    for part in ("dos", "windows/win31", "windows/win31/vxd"):
        known.update(str(p.relative_to(root)) for p in (root/part).glob("build-*.sh"))
    return known


def preflight(jobs, root, env):
    """Check inventory and tools before removing even one existing output."""
    problems = []
    seen = set()
    covered = {j.command[1] for j in jobs if j.command[0] == "sh"}
    covered.update(path for j in jobs for path in j.includes)
    for path in sorted(recipe_inventory(root)-covered):
        problems.append("unclassified native recipe (update build plan): "+path)
    for job in jobs:
        source = job.command[1] if job.command[0] == "sh" else job.command[-1]
        for path in (source,) + job.includes:
            if not (root/path).is_file():
                problems.append("missing source/recipe: " + path)
        for path in job.outputs:
            if path in seen:
                problems.append("duplicate output in plan: " + path)
            seen.add(path)
    if not env.get("WATCOM"):
        problems.append("WATCOM is not set (configure Open Watcom first)")
    for tool in REQUIRED:
        if shutil.which(tool, path=env.get("PATH", "")) is None:
            problems.append("tool not found on PATH: " + tool)
    return problems


def clean_environment(env):
    return {key: value for key, value in env.items() if key not in VARIANT_FLAGS}


def remove_outputs(root, job):
    for output in job.outputs:
        path = root/output
        path.parent.mkdir(parents=True, exist_ok=True)
        if path.is_symlink() or path.exists():
            path.unlink()


def execute(jobs, root, env):
    """Continue independent jobs on failure, but never report stale success."""
    log_path = root/LOG
    log_path.parent.mkdir(parents=True, exist_ok=True)
    failed = []
    with log_path.open("w", encoding="utf-8") as log:
        for index, job in enumerate(jobs, 1):
            command = " ".join(shlex.quote(arg) for arg in job.command)
            heading = "[{}/{}] {}".format(index, len(jobs), job.label)
            print(heading, flush=True)
            log.write(heading+"\n$ "+command+"\n")
            try:
                remove_outputs(root, job)
                result = subprocess.run(job.command, cwd=root, env=env,
                                        stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                        encoding="utf-8", errors="replace")
                output = result.stdout
                reason = ("exit {}".format(result.returncode)
                          if result.returncode else "")
                if not reason:
                    for rel in job.outputs:
                        path = root/rel
                        if not path.is_file() or path.stat().st_size == 0:
                            reason = "missing/empty output: "+rel
                            break
            except OSError as exc:
                output, reason = "", str(exc)
            log.write(output)
            if reason:
                try:
                    remove_outputs(root, job)
                except OSError as exc:
                    reason += "; failed to remove output: "+str(exc)
                failed.append((job.label, reason))
                log.write("\nFAIL: "+reason+"\n\n")
                print("  FAIL: "+reason, flush=True)
                for line in output.splitlines()[-25:]:
                    print("  "+line)
            else:
                log.write("\nPASS\n\n")
            log.flush()
        summary = "{} passed, {} failed, {} jobs".format(len(jobs)-len(failed),
                                                         len(failed), len(jobs))
        log.write(summary+"\n")
        for label, reason in failed:
            log.write("FAIL: "+label+": "+reason+"\n")
        print(summary)
        for label, reason in failed:
            print("FAIL: "+label+": "+reason)
    print("Full compiler/linker/audit log: "+str(log_path))
    return 1 if failed else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--list", action="store_true", help="print the plan without Watcom")
    args = parser.parse_args()
    jobs = plan()
    if args.list:
        for job in jobs:
            print(job.label)
        print("{} planned jobs (no tools invoked)".format(len(jobs)))
        return 0
    env = clean_environment(os.environ)
    problems = preflight(jobs, ROOT, env)
    if problems:
        for problem in problems:
            print("ERROR: "+problem, file=sys.stderr)
        print("Preflight failed; no outputs or previous log changed.", file=sys.stderr)
        return 1
    return execute(jobs, ROOT, env)


if __name__ == "__main__":
    sys.exit(main())
