"""Host orchestration of PALVCTX, including fail-closed/reporting paths."""
import os
from pathlib import Path
import subprocess
import tempfile

exe = Path("tests/exes/vctx-dos-test").resolve()

def run(args, fault, code, *expected):
    with tempfile.TemporaryDirectory() as tmp:
        log = Path(tmp) / "PALVCTX.TXT"
        log.write_text("stale log")
        env = {k: v for k, v in os.environ.items() if not k.startswith("PAL_")}
        if len(args)==2 and args[0]=="ET4K":
            env["PAL_ET_PAGES"]=str(int(args[1])//256)
        if fault:
            env[fault] = "1"
        proc = subprocess.run([str(exe), *args], cwd=tmp, env=env,
                              capture_output=True, text=True, timeout=30)
        report = log.read_text()
        assert proc.returncode == code, (proc.returncode, proc.stderr, report)
        assert "stale log" not in report and "BUILD v0207" in report
        assert f"Result exit code={code}" in report
        for fragment in expected:
            assert fragment in report, (fragment, report)
        if code == 2:
            assert "Starting mode" not in report, report
        return report

success = run(["256"], None, 0, "PASS: mode 03", "PASS: mode 12",
              "PASS: mode 13", "scratch=65535", "scratch=0", "scratch=32769",
              "Capture bytes=262144 capture=1 restore=1 register replay=1")
assert success.count("Capture bytes=262144 capture=1 restore=1") == 3
assert success.count("Text restored=03 page 0") == 3
for name in ("Expected latches", "Captured latches", "Latches after capture",
             "Latches after restore"):
    assert success.count(f"{name}=1F,46,AD,14") == 3, success
run([], None, 2, "usage PALVCTX 256")
run(["512"], None, 2, "usage PALVCTX 256")
run(["256"], "PAL_WINDOWS", 2, "Windows detected")
run(["256"], "PAL_ENH", 2, "Windows detected")
run(["256"], "PAL_BAD_INITIAL", 2, "initial BIOS mode 03")
run(["256"], "PAL_REFUSE", 1, "FAIL: mode 12 phase=BIOS mode")
run(["256"], "PAL_BAD_LAYOUT", 1, "FAIL: mode 13 phase=BIOS layout")
run(["256"], "PAL_ALIAS", 1, "FAIL: mode 03 phase=capture")
run(["256"], "PAL_LATCH_BAD", 1, "FAIL: mode 03 phase=capture")
run(["256"], "PAL_CAPTURE_ORACLE_BAD", 1, "phase=capture physical oracle")
run(["256"], "PAL_RESTORE_ORACLE_BAD", 1, "phase=restore physical oracle")
run(["256"], "PAL_RESTORE_BAD", 1, "FAIL: mode 03 phase=restore")
run(["256"], "PAL_REG_BAD", 1, "FAIL: mode 12 phase=VGA register capture/replay")
run(["256"], "PAL_TEXT_BAD", 1, "Text restored=FAILED")
for kib in (256,512,1024):
    report = run(["ET4K",str(kib)], None, 0, "Board=ET4000AX",
                 f"Capture bytes={kib*1024} capture=1 restore=1",
                 "ET4K CR32-37=", "PASS: mode 03", "PASS: mode 12", "PASS: mode 13")
    assert report.count(f"Capture bytes={kib*1024} capture=1 restore=1")==4
    assert report.count("ET4K CR32-37=")==4
    assert report.count("Text restored=03 page 0")==4
    assert ("PASS: mode 2F" if kib==256 else "PASS: mode 2E") in report
run(["ET4K","512"], "PAL_ET_LINEAR", 1, "phase=ET4K extension inventory/segmented mapping")
run(["ET4K","1024"], "PAL_ET_ALIAS", 1, "phase=capture")
print("PASS: PALVCTX DOS workflow, base VGA and ET4000AX physical-layout cases and refusal/fault paths (host mock)")
