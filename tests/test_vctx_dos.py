"""Host orchestration of PALVCTX, including fail-closed/reporting paths."""
import os
from pathlib import Path
import subprocess
import tempfile

exe = Path("tests/exes/vctx-dos-test").resolve()

def run(args, fault, code, *expected):
    command=next(iter(args), "")
    reset=command in ("RETURN","RESET")
    with tempfile.TemporaryDirectory() as tmp:
        log = Path(tmp) / "PALVCTX.TXT"
        log.write_text("stale log")
        env = {k: v for k, v in os.environ.items() if not k.startswith("PAL_")}
        if len(args)>=2 and args[-2]=="ET4K" and args[-1] in ("256","512","1024"):
            env["PAL_ET_PAGES"]=str(int(args[-1])//256)
        if len(args)>1 and args[0]=="QUAL":
            env["PAL_ADDR_ET" if args[1]=="ET4K" else "PAL_ADDR_IBM"]="1"
        if reset: env["PAL_RESET_PROBE"]="1"
        if fault:
            env[fault] = "1"
        proc = subprocess.run([str(exe), *args], cwd=tmp, env=env,
                              capture_output=True, text=True, timeout=60 if reset else 30)
        report = log.read_text()
        assert proc.returncode == code, (proc.returncode, proc.stderr, report)
        assert "stale log" not in report and ("BUILD v0307" if command=="RETURN" else "BUILD v0304" if reset else "BUILD v0221") in report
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
for board in (["256"],["ET4K","256"],["ET4K","512"],["ET4K","1024"]):
    for fault in (None,"PAL_ACCESS_BUFFERED"):
        report=run(["ACCESS",*board],fault,0,"Access cases passed=24/24",
                   "Text restored=03 page 0")
        assert report.count("PASS: access")==24 and "Starting mode" not in report
run(["ACCESS"],None,2,"usage PALVCTX")
run(["ACCESS","256"],"PAL_WINDOWS",2,"Windows detected")
run(["ACCESS","256"],"PAL_REFUSE",1,"FAIL: access setup BIOS mode")
run(["ACCESS","256"],"PAL_ACCESS_DAC_BAD",1,"phase=DAC continuation")
run(["ACCESS","256"],"PAL_ACCESS_AC_BAD",1,"phase=continuation readback")
run(["ACCESS","ET4K","512"],"PAL_ACCESS_DROP_BANK",1,"phase=extension bank replay")
run(["ACCESS","ET4K","512"],"PAL_ACCESS_EXT_CHANGED",1,"phase=extension bank replay")
run(["ACCESS","ET4K","512"],"PAL_ET_LINEAR",1,"phase=extension inventory")
print("PASS: PALVCTX ACCESS native workflow model, 24 cases per board/commit model and continuation faults")
print("PASS: PALVCTX DOS workflow, base VGA and ET4000AX physical-layout cases and refusal/fault paths (host mock)")

for board in (["256"],["ET4K","256"],["ET4K","512"],["ET4K","1024"]):
    for fault in (None,"PAL_ACCESS_BUFFERED"):
        report=run(["CONTEXT",*board],fault,0,
                   "Context switches passed=4/4; release=PASS",
                   "Text restored=03 page 0")
        assert report.count("PASS: context switch")==4
        assert "clock=01" in report and "clock=21" in report
        assert ("KEY calls=10" if board[0]=="ET4K" else "KEY calls=0") in report
        if board[-1]=="1024":
            assert "bank=32" in report and "bank=23" in report
run(["CONTEXT"],None,2,"usage PALVCTX")
run(["CONTEXT","256"],"PAL_WINDOWS",2,"Windows detected")
run(["CONTEXT","256"],"PAL_REFUSE",1,"phase=BIOS mode/layout","Text restored=03 page 0")
run(["CONTEXT","256"],"PAL_LATCH_BAD",1,"phase=prepare A")
run(["CONTEXT","ET4K","1024"],"PAL_ET_ALIAS",1,"phase=prepare A")
run(["CONTEXT","ET4K","512"],"PAL_ET_LINEAR",1,"phase=prepare A")
run(["CONTEXT","ET4K","512"],"PAL_ACCESS_DROP_BANK",1,"phase=restore incoming","physical A=0 B=0")
run(["CONTEXT","ET4K","512"],"PAL_ACCESS_EXT_CHANGED",1,"phase=restore incoming","physical A=0 B=0")
run(["CONTEXT","256"],"PAL_CONTEXT_DROP_CLOCK",1,"phase=restore incoming","physical A=0 B=0")
run(["CONTEXT","256"],"PAL_ACCESS_AC_BAD",1,"phase=palette/AC oracle")
print("PASS: PALVCTX CONTEXT native workflow, four ownership grants and release per board/commit model, faults revoke both")

for fault in (None,"PAL_ACCESS_BUFFERED"):
    report=run(["CROSS","256"],fault,0,"Cross-mode 03/13 register and memory replay=PASS",
               "Context switches passed=4/4; release=PASS","Text restored=03 page 0")
    assert report.count("Verified physical BIOS image mode=03 SR04=02 GC05=10 GC06=0E")==2
    assert report.count("Verified physical BIOS image mode=13 SR04=0E GC05=40 GC06=05")==2
run(["CROSS","256"],"PAL_CROSS_DROP_TIMING",1,"phase=restore incoming","physical A=0 B=0")
run(["CROSS","256"],"PAL_BAD_LAYOUT",1,"phase=prepare B BIOS mode/layout")
run(["CROSS","256"],"PAL_WINDOWS",2,"Windows detected")
for kib in (256,512,1024):
    report=run(["CROSS","ET4K",str(kib)],None,0,
               "Cross extension inventory match","Cross-mode 03/13 register and memory replay=PASS",
               "KEY calls=10","Text restored=03 page 0")
    assert report.count("PASS: context switch")==4
    report=run(["CROSS","ET4K",str(kib)],"PAL_SURVEY_DIFFERENT",1,
               "phase=cross extension eligibility","Text restored=03 page 0")
    assert "Starting context switch" not in report
run(["CROSS","ET4K","512"],"PAL_ET_LINEAR",1,"phase=prepare A")
run(["CROSS","ET4K","512"],"PAL_ACCESS_EXT_CHANGED",1,"phase=restore incoming","physical A=0 B=0")
run(["CROSS","ET4K","512"],"PAL_CROSS_PREFLIGHT_CHANGED",1,"phase=cross extension preflight","physical A=0 B=0")
print("PASS: PALVCTX CROSS IBM and ET4K text/chain-4 replay, timing faults and strict extension eligibility")

for board in (["256"],["ET4K","256"],["ET4K","512"],["ET4K","1024"]):
    for fault in (None,"PAL_MEM_ALIGNED"):
        report=run(["MEMORY",*board],fault,0,
                   "Memory write cases=68/68 read cases=260/260",
                   "Address mapping observations=2/2","Text restored=03 page 0")
        assert report.count("same-row=MATCH")==2
        assert report.count("odd-even CPU=")==4 and report.count("chain4 CPU=")==4
        assert "marker=91 plane=0 address="+("1632" if fault else "816") in report
        assert "marker=94 plane=1 address="+("1634" if fault else "817") in report
        assert "marker=94 plane=3 address="+("4660" if fault else "1165") in report
        assert "Memory pipeline source page="+str(int(board[-1])//256-1)+" destination page=0" in report
run(["MEMORY"],None,2,"usage PALVCTX")
run(["MEMORY","256"],"PAL_WINDOWS",2,"Windows detected")
run(["MEMORY","256"],"PAL_REFUSE",1,"phase=BIOS mode/layout","Text restored=03 page 0")
run(["MEMORY","256"],"PAL_MEM_BAD_READ",1,"phase=read pipeline","Mismatch color comparison","Address mapping observations=2/2")
run(["MEMORY","256"],"PAL_MEM_BAD_WRITE",1,"phase=write pipeline","Mismatch destination","Address mapping observations=2/2")
run(["MEMORY","256"],"PAL_MEM_BAD_LATCH",1,"phase=write pipeline","Mismatch post-write latch")
run(["MEMORY","256"],"PAL_MEM_MODE3_NO_ALU",1,"phase=write pipeline","Write case mode=3 logic=1 variant=4","read cases=260/260","Address mapping observations=2/2")
run(["MEMORY","256"],"PAL_BAD_LAYOUT",1,"phase=chain4 mapping")
run(["MEMORY","ET4K","512"],"PAL_ET_LINEAR",1,"phase=BIOS mode/layout")
print("PASS: PALVCTX MEMORY native workflow model, pipeline cases and two empirical layouts, refusal and injected faults")

# Address provenance allows distinct retained, same-row and other-row
# latches with the same correct byte locations. Incorrect candidate
# profiles fail location verification, not the observation of latches.
report=run(["ADDR","256"],"PAL_ADDR_IBM",0,"odd-even location cases=16/16 complete tags=PASS",
           "chain4 location cases=12/12 complete tags=PASS","Address provenance suites=2/2")
assert report.count(" PRIOR")==56
assert report.count("Latch transition control")==6
for kib in (256,512,1024):
    report=run(["ADDR","ET4K",str(kib)],"PAL_ADDR_ET",0,
               "odd-even location cases=16/16 complete tags=PASS",
               "chain4 location cases=12/12 complete tags=PASS","Address provenance suites=2/2")
    assert report.count(" PRIOR")==32 and report.count(" SAME")==24
report=run(["ADDR","ET4K","1024"],"PAL_ADDR_ALT_LATCH",0,"Address provenance suites=2/2")
assert report.count(" OTHER")==32 and report.count(" SAME")==24
run(["ADDR","256"],None,1,"FAIL: address odd-even","FAIL: address chain4")
run(["ADDR","256"],"PAL_WINDOWS",2,"Windows detected")
run(["ADDR","ET4K","512"],"PAL_ET_LINEAR",1,"Address provenance suites=0/2")
print("PASS: PALVCTX ADDR tagged physical row provenance, separate byte/latch locations and wrong profile refusal")


# Qualification is observational: a changed post-write latch or a
# stuck status signal is evidence, not a control failure. Both DAC
# policies and different KEY outcomes stay distinguishable.
for board,layout in ((["256"],"PAL_ADDR_IBM"),(["ET4K","1024"],"PAL_ADDR_ET")):
    report=run(["QUAL",*board],layout,0,"DAC controls=PASS policy=COMPONENT",
               "MASK preservation matches=19/19","STATUS AC reset=PASS",
               "WRITE-LATCH mode=03 completed=4/4 retained=4/4",
               "WRITE-LATCH mode=13 completed=4/4 retained=4/4",
               "Text restored=03 page 0")
    assert ("QUAL completed sections=5/5" if board[0]=="256" else "QUAL completed sections=6/6") in report
    if board[0]=="ET4K":
        assert "KEY full-disable" in report and "protection=BLOCKED" in report and "KEY observation controls=PASS" in report
report=run(["QUAL","ET4K","1024"],"PAL_ACCESS_BUFFERED",0,
           "DAC controls=PASS policy=TRIPLET","QUAL completed sections=6/6")
report=run(["QUAL","256"],"PAL_MEM_BAD_LATCH",0,
           "WRITE-LATCH mode=03 completed=4/4 retained=0/4",
           "WRITE-LATCH mode=13 completed=4/4 retained=0/4","QUAL completed sections=5/5")
report=run(["QUAL","ET4K","1024"],"PAL_QUAL_KEY_ALWAYS",0,"KEY full-disable","protection=WRITABLE")
assert "protection=WRITABLE" in next(line for line in report.splitlines() if line.startswith("KEY full-disable"))
run(["QUAL","256"],"PAL_QUAL_STATUS_STUCK",0,"VR-transitions=0","QUAL completed sections=5/5")
run(["QUAL"],None,2,"usage PALVCTX")
run(["QUAL","256"],"PAL_WINDOWS",2,"Windows detected")
run(["QUAL","256"],"PAL_REFUSE",1,"FAIL: QUAL initial BIOS mode/layout")
run(["QUAL","ET4K","512"],"PAL_ET_LINEAR",1,"FAIL: QUAL initial BIOS mode/layout")
print("PASS: PALVCTX QUAL grouped DAC masks status routed write-latches and KEY observations, recovery and refusal")

# Optional latch readback: distinguish support from mere selector
# readback, and reject a destructive read even if first bytes match.
run(["LATCHREG","256"],None,0,"LATCHREG passed=6/6","Text restored=03 page 0")
run(["LATCHREG","ET4K","1024"],None,0,"LATCHREG passed=16/16","Text restored=03 page 0")
run(["LATCHREG","256"],"PAL_LATCHREG_ABSENT",1,"compare=FAIL","LATCHREG passed=0/6")
run(["LATCHREG","256"],"PAL_LATCHREG_CORRUPT",1,"oracle+VRAM=FAIL","LATCHREG passed=0/6")
print("PASS: PALVCTX LATCHREG supported, absent and destructive read distinctions")

board=["RESET","ET4K","1024"]
report=run(board,None,0,"RESET build v0304","RESET text=PASS planar=PASS","Text restored=03 page 0")
assert report.count("SR01-04=010F0006")==4 and "bank=11/11" in report
assert report.count("zero-repeat=PASS")==4
assert report.count("Owner KEY 01/Misc/29 live inventory=PASS")==4
run(board,"PAL_RESET_LOCK_GC",1,"Owner KEY 01/Misc/29 live inventory=FAIL")
run(board,"PAL_RESET_LOCK_EFFECTIVE",1,"AC16 trial before=80 after=00")
assert report.count("Standard attributes and full DAC palette=PASS")==4
run(board,"PAL_AC17_PALETTE",1,"Standard attributes and full DAC palette=FAIL")
for index in ("16","17"):
    assert report.count(f"AC{index} prior=000 after=000 next=000 PASS")==4
run(board,"PAL_AC17_NONZERO",1,"AC17 prior=001 after=100 next=100 FAIL")
run(board,"PAL_AC17_DAMAGE",1,"full VRAM=FAIL","VRAM offset=1048575")
assert report.count("latches=SKIPPED full VRAM=PASS")==2
assert report.count("latches=PASS full VRAM=SKIPPED")==2
assert report.count("A000 plane reads=PASS")==2
assert report.count("AC phase=PASS DAC continuation=11,22,33")==4
run(board,"PAL_RESET_AC_LOST",1,"AC phase=FAIL")
run(board,"PAL_RESET_DAC_LOST",1,"RESET text=FAIL planar=FAIL")
run(board,"PAL_RESET_KEY_LOST",1,"AC16 trial before=80 after=00 expected=80","full VRAM=PASS")
run(board,"PAL_RESET_LATCH_LOST",1,"latches=FAIL full VRAM=SKIPPED",
    "Memory passes text=PASS planar=PASS; latch passes text=FAIL planar=FAIL")
run(board,"PAL_RESET_ENTRY_WITNESS_BAD",1,"entry mode-1 latch witness",
    "Memory passes text=PASS planar=PASS; latch passes text=FAIL planar=FAIL")
run(board,"PAL_RESET_SCRATCH_LOST",1,"VRAM offset=4660",
    "Memory passes text=FAIL planar=FAIL; latch passes text=PASS planar=PASS")
run(board,"PAL_RESET_VRAM_LOST",1,"full VRAM=FAIL","VRAM offset=1048575")
run(board,"PAL_ACCESS_EXT_CHANGED",1,"inventory=FAIL","full VRAM=SKIPPED")
run(board,"PAL_RESET_CR3F",1,"before=01 after=01 zero-repeat=SKIPPED")
run(["RESET","ET4K","512"],None,2,"confirmed 1MiB only")
run(board,"PAL_WINDOWS",2,"Windows detected")
print("PASS: RESET stock setup prefix, both bank witnesses, VRAM, latch, protected register, CR3F and preflight failures")

return_case=["RETURN","ET4K","1024"]
report=run(return_case,None,0,"RETURN graphics-to-text memory=PASS latches=PASS","Text restored=03 page 0")
assert report.count("bank=00/00 Misc=E3/67 SR01-04=00030002")==2
assert report.count("AC phase=PASS DAC continuation=11,22,33")==2
assert report.count("zero-repeat=PASS")==2
run(return_case,"PAL_RESET_VRAM_LOST",1,"RETURN graphics-to-text memory=FAIL latches=PASS")
run(return_case,"PAL_RESET_LATCH_LOST",1,"RETURN graphics-to-text memory=PASS latches=FAIL")
run(["RETURN","ET4K","512"],None,2,"confirmed 1MiB only")

assert "B800 text and A000 font aperture checks=PASS" in report
assert report.count("AC17 prior=000 after=000 next=000 PASS")==2
run(return_case,"PAL_RETURN_FONT_WRONG_PLANE",1,"RETURN graphics-to-text memory=FAIL latches=PASS")
run(return_case,"PAL_AC17_NONZERO",1,"AC17 prior=001 after=100 next=100 FAIL")
