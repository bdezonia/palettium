"""Mock DOS integration: actual diagnostic logic, no native ABI or I/O."""
import os
import pathlib
import subprocess
import tempfile

root = pathlib.Path(__file__).resolve().parents[1]
exe = root / "tests/exes/et4k-dos-test"
with tempfile.TemporaryDirectory() as work:
    path = pathlib.Path(work) / "ET4KTEST.TXT"

    def run(args, expected, *markers, env=None):
        # Prove the prior run is replaced, not appended.
        path.write_text("STALE DATA\n")
        proc = subprocess.run([str(exe), *args], cwd=work,
                              env=dict(os.environ, **(env or {})),
                              text=True, capture_output=True, timeout=15)
        assert proc.returncode == expected, (proc.returncode, proc.stdout, proc.stderr)
        log = path.read_text()
        assert "STALE DATA" not in log
        assert "PALETTIUM ET4KTEST BUILD v0135" in log
        assert f"Result exit code={expected}" in log
        for marker in markers:
            assert marker in log, (marker, log)
        return log, proc.stdout

    log, out = run(["512", "800"], 0, "BIOS request=30 actual=30 restored=03",
                   "Full visible framebuffer readback: PASS (480000 bytes)",
                   "Waiting for Q", "Q received", "PASS: ET4000AX VRAM readback")
    assert "Graphics displayed;" not in out
    run(["512"], 0, "Trying 640x480x256", "Q received", env={"PAL_UPPER_Q": "1"})
    run(["INFO"], 0, "INFO finished")
    run(["256", "800"], 2, "Usage:")
    run(["512", "800"], 1, "BIOS request=30 actual=03 restored=03",
        "setup failed", env={"PAL_MODE_REFUSE": "1"})
    run(["512", "800"], 1, "FAIL: mode 30h readback offset=", "restored=03",
        env={"PAL_ALIAS": "1"})
    path.unlink()
    path.mkdir()
    proc = subprocess.run([str(exe), "512", "800"], cwd=work,
                          text=True, capture_output=True, timeout=15)
    assert proc.returncode == 1 and "test not started" in proc.stdout
print("PASS: ET4KTEST Q-only wait, extended keys, flushed checkpoint, fresh report, success/refusal/readback failure and log-open failure")
