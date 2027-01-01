# v0366 DOS idle observation

Apply over v0365 in the existing disposable Enhanced mode 86Box lab. Use non-sensitive test content.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-dos

Copy build/dos/PALDISP.EXE and tests/exes/PALGRAB.EXE to A:. Leave PALPM.386, PALVDBG.386 and SYSTEM.INI alone.
In one windowed MS-DOS Prompt run CLS then A:\PALDISP /WATCH. At the SPACE prompt switch to Program Manager and run A:\PALGRAB.EXE /WATCH. Leave it open and unminimized. Return to the actual DOS prompt and press Space once. Wait for the new command prompt. Use only these internal commands, waiting two seconds after each line.

    ECHO ALPHA366
    VER
    ECHO BRAVO366
    EXIT

EXIT once ends the nested shell. Wait for WATCH DONE or INCOMPLETE. Switch to PALGRAB, wait two seconds and close it with Alt+F4. Return A:\PALDISP.TXT. If the viewer fails to start, Esc cancels the sender before installation. Do not load TSRs, change modes or terminate the parent during the test. If INT 28h changed, close the DOS window.

v0365 native run confirmed ten accepted, ten background, ten painted, 3FF, no failures. v0366 preserves /LIVE and /SNAP. It tests one unmodified COMMAND.COM under PALDISP. The parent seeds font and palette, then temporarily chains INT 28h around spawnl. The handler uses a private stack and reentry guard. It samples at most once per 12 BIOS ticks, compares page zero and cursor, and sends at most 60 changed frames via the existing V86 interface. It never opens the floppy from the interrupt. Normal child exit restores and checks the vector. A foreign chain triggers a defensive resident fallback until the DOS window closes. No persistent installation is intended.

The viewer accepts verified newer snapshots. One slot means skipped intermediate frames are possible. Look for baseline=0 markers=3 (standalone ALPHA366 and BRAVO366 lines), child=0, idle and background nonzero, error=0 and failures=0. DOS error 1 indicates unsupported mode and 2 indicates interrupted upload. Zero idle calls may mean Windows consumed the interrupt. This test cannot cover a busy program that never enters DOS idle, graphics or a different VM. Host C fixture covered suppression, markers and the limit. Assembly, shell execution and native message delivery await local verification.
