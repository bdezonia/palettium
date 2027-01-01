# v0368 BIOS status polling

Apply over v0367 in the existing disposable Windows 3.1 Enhanced mode 86Box lab. Use non-sensitive content.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-dos

Replace build/dos/PALDISP.EXE and tests/exes/PALGRAB.EXE on writable A:. Keep PALPM.386, PALVDBG.386 and SYSTEM.INI unchanged.

In a windowed MS-DOS Prompt run CLS then A:\PALDISP /BUSY. Wait for the SPACE prompt. In Program Manager run A:\PALGRAB.EXE /BUSY. Leave the viewer open and unminimized, switch back to the real MS-DOS Prompt and press Space once. Leave DOS active until BUSY DONE or INCOMPLETE. No commands or EXIT needed. Wait two seconds then close PALGRAB with Alt+F4. Return A:\PALDISP.TXT. Esc before Space cancels the sender. If warned of a changed vector, close that DOS window.

v0366 delivered 25 background updates. v0367 enabled case-insensitive matching. /BUSY exercises that same detector and tracks three separate transient labels on row 21. The parent selects INT 16h instead of the /WATCH INT 28h path. Only AH=01h or 11h are sampled and all calls chain to the prior vector. A 12 tick gate avoids switching stacks for every poll. The observer uses the existing mode, consistency, change and checksum checks. The automatic /SPIN child uses B800 writes, BIOS tick reads and AH=01h status calls. It does not invoke PALPM or DOS idle in the loop. Each label lasts 48 ticks and the row is restored before termination. This is a controlled workload. No general capture of programs that never poll is claimed.

Look for installed=1 child=0 restored=1 error=0, nonzero background, markers=3 transient=7 ordered=3 and failures=0. Extra frames may occur during launch. The transient bits represent alpha366, bravo366 and finished in the expected row and attribute. Callbacks counts admitted observations, not total BIOS polls. Empty slot readings can occur during transfer. Child 7 indicates the wrong video mode, 8 a stalled tick count. The focused host C fixture simulated ticks and status calls and checked recognition and row restoration. Native assembly, chaining, scheduling and display remain unverified.
