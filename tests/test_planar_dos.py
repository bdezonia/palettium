"""Run the host-annotated DOS probe; no hardware or Watcom ABI claims."""
import os
import pathlib
import subprocess
import tempfile

exe = pathlib.Path(__file__).resolve().parents[1] / "tests/exes/planar-dos-test"
with tempfile.TemporaryDirectory() as work:
    path = pathlib.Path(work) / "PALPLAN.TXT"

    def run(args, code, *markers, env=None):
        path.write_text("stale\n")
        proc = subprocess.run([str(exe), *args], cwd=work, text=True,
                              env=dict(os.environ, **(env or {})), capture_output=True, timeout=15)
        assert proc.returncode == code, (proc.stdout, proc.stderr)
        log = path.read_text()
        assert "stale" not in log
        assert "PALETTIUM PALPLAN BUILD v0142" in log
        assert f"Result exit code={code}" in log
        for marker in markers:
            assert marker in log, (marker, log)

    run(["512"], 0, "BIOS request=12 actual=12",
        "PASS: all 153600 logical bytes and 153600 physical plane bytes.",
        "PASS: BIOS readback of 256 tile centers", "BIOS restored=03")
    run(["512"], 1, "FAIL: BIOS mode refused", "BIOS restored=03", env={"PAL_REFUSE":"1"})
    run(["512"], 1, "FAIL: unexpected planar layout registers", "BIOS restored=03",
        env={"PAL_BAD_LAYOUT":"1"})
    run(["512"], 1, "FAIL: physical plane=", "BIOS restored=03", env={"PAL_ALIAS":"1"})
    run(["512", "PALETTE"], 0, "test=PALETTE",
        "PASS: 16 identity AC entries, 48 DAC components",
        "Color 07 AC=07 DAC=20,20,20",
        "Color 08 AC=08 DAC=30,30,30",
        "PASS: BIOS readback of 16 palette tile centers",
        "PASS: palette unchanged after chart and BIOS pixel reads",
        "BIOS restored=03")
    run(["512", "PALETTE"], 0, "PASS: palette unchanged", "BIOS restored=03",
        env={"PAL_MONO":"1"})
    run(["512", "PALETTE"], 1, "FAIL: palette programming result=0",
        "BIOS restored=03", env={"PAL_BAD_ACMODE":"1"})
    for fault in ("PAL_BAD_ATTR","PAL_BAD_MASK","PAL_BAD_DAC"):
        run(["512", "PALETTE"], 1, "FAIL: palette programming result=-1",
            "BIOS restored=03", env={fault:"1"})
    run(["512", "PALETTE"], 1, "FAIL: palette changed after chart",
        "BIOS restored=03", env={"PAL_DRIFT":"1"})
    run(["64"], 2, "FAIL: invalid configuration")
    run(["512", "OTHER"], 2, "FAIL: invalid configuration")
print("PASS: mock DOS planar probe, mode/layout refusals, raw plane alias detection, chart BIOS samples and Q-only exit; fixed16 AC/DAC mapping and injected faults")
