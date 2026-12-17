#!/usr/bin/env python3
"""Sparse PALVCTX PACKBANK workflow; explicit alternative hardware models."""
import os
from pathlib import Path
import subprocess
import tempfile

exe = Path("tests/exes/vctx-dos-test").resolve()

def run(fault, code, *expected, board=("ET4K", "1024")):
    with tempfile.TemporaryDirectory() as tmp:
        log = Path(tmp) / "PALVCTX.TXT"
        log.write_text("stale log")
        env = {k: v for k, v in os.environ.items() if not k.startswith("PAL_")}
        if board[0] == "ET4K":
            env["PAL_ET_PAGES"] = str(int(board[1]) // 256)
        env["PAL_PACKBANK_BUDGET"] = "1"  # 15,360 graphics accesses max
        if fault:
            env[fault] = "1"
        result = subprocess.run([str(exe), "PACKBANK", *board], cwd=tmp,
                                env=env, capture_output=True, text=True, timeout=10)
        report = log.read_text()
        assert result.returncode == code, (result.returncode, result.stderr, report)
        assert "stale log" not in report and f"Result exit code={code}" in report
        for part in expected:
            assert part in report, (part, report)
        if code == 2:
            assert "Starting packed bank" not in report
        else:
            assert "PACKBANK build v0263" in report and "Text restored=03 page 0" in report
        return report

passed = run(None, 0, "PACKBANK seeded=4096/4096", "PACKBANK baseline=4096/4096",
             "PACKBANK packed reads=2048/2048", "PACKBANK packed writes=1024/1024",
             "PACKBANK final target+guards=4096/4096", "PACKBANK result=PASS",
             "PACKBANK mapping controls restored=PASS")
for b in range(16):
    assert f"read bank={b:X} write={(b+1)%16:X} hits=128/128" in passed
    assert f"write bank={b:X} read={(b+1)%16:X}" in passed
run("PAL_PACKBANK_READ_SWAP", 1, "read mismatch", "final target+guards=4096/4096", "result=FAIL")
run("PAL_PACKBANK_WRITE_SWAP", 1, "packed reads=2048/2048", "final mismatch", "result=FAIL")
run("PAL_PACKBANK_ALIAS", 1, "read mismatch", "final mismatch", "result=FAIL")
run("PAL_PACKBANK_WRONG_SCALE", 1, "read mismatch", "final mismatch", "result=FAIL")
run("PAL_PACKBANK_GUARD", 1, "packed reads=2048/2048", "final mismatch", "result=FAIL")
run("PAL_ET_ALIAS", 1, "baseline mismatch", "FAIL: PACKBANK reference/bank/register control")
run("PAL_PACKBANK_STUCK", 1, "FAIL: PACKBANK reference/bank/register control")
run("PAL_PACKBANK_BAD_LAYOUT", 1, "FAIL: PACKBANK initial BIOS mode/layout")
run("PAL_ET_LINEAR", 1, "FAIL: PACKBANK initial BIOS mode/layout")
run("PAL_WINDOWS", 2, "Windows detected")
run("PAL_BAD_INITIAL", 2, "initial BIOS mode 03")
for board in (("256",), ("ET4K", "256"), ("ET4K", "512")):
    run(None, 2, "usage PALVCTX PACKBANK ET4K 1024", board=board)
print("PASS: sparse PALVCTX PACKBANK all 16 banks, independently selected read/write nibbles, page endpoints and guard rows, bounded access budget and alternative map refusals")
