# v0304 — attribute-controller qualification and Windows retry

Apply this overlay over v0303. Build both components on the Watcom host
from the project root.

    sh dos/build-vctx.sh
    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger --trace-com2
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger --trace-com2

After pack PASS, with the backed-up disposable VM powered off, install
build/dos/PALVCTX.EXE in the DOS working directory and replace
C:\WINDOWS\SYSTEM\PALVDBG.386 with build/vdd-raw/et4k/PALVDBG.386.
Use the existing SYSTEM.INI, stock VGA display/grabber, and ISABugger
configuration. Existing COM2 settings may be left as they are.

1. Cold boot plain DOS in normal 80x25 text mode. From a writable
   directory run PALVCTX RESET ET4K 1024 once. This destructive test
   seeds video RAM. The console prints the result. On failure stop
   here, power off and retrieve PALVCTX.TXT.
2. If the console reports result=0, cold boot again and run WIN /3 /B
   once. If Program Manager appears, exit normally and try VER at the
   DOS prompt. If Windows aborts, capture the status bar and power off
   before guest file access.
3. Return PALVCTX.TXT, the screenshot and the outcome. Retrieve BOOTLOG
   offline after failure. Include host pal.log if new bytes appeared.
   A screenshot can identify a refused AC write without serial output.

Use the fresh DOS result to qualify the AC16/17 repeats and subsequent KEY sequence
on this 1 MiB AX VM. Earlier native RESET results covered AC16 access;
they did not exercise the subsequent AC17 zero repeat.
