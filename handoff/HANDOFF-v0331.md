# v0331 — Two DOS windows

v0330 passed the maintainer's focused check and raw build. This overlay changes the DOS diagnostic only. From the Watcom environment run

    cd ~/dev/palettium
    mkdir -p build/dos
    wcl -bt=dos -ml -zq -fe=build/dos/PALDISP.EXE dos/paldisp.c

Copy only build/dos/PALDISP.EXE to A:\PALDISP.EXE on a writable floppy. Keep the disk mounted. No VxD change. Keep PALVDBG.386 untouched. The /BDA operation still identifies its v0328 protocol.

In the stock VGA clone running Windows 3.1 Enhanced, open two separate windowed MS-DOS Prompts before running either command. Keep both open. Use the mouse to switch. No full-screen toggling.

1. First prompt, run A:\PALDISP /A and leave it waiting. This replaces A:\PAL331.TXT.
2. Second prompt, run A:\PALDISP /B and leave it waiting.
3. Return to the first prompt, press Enter and wait for the DOS prompt.
4. Return to the second prompt, press Enter and return A:\PAL331.TXT.

If either command stops early, press Esc in any waiting copy so it restores its own saved cursor. Keep any report and send the message. Avoid Ctrl+C or closing a window during the probe.

Each process temporarily changes its own DOS page 7 cursor word at 0040:005E, inside the first VGA instance range. Page 0 must be active in mode 3. A writes 0713h and B writes 0D29h. The floppy report orders the observations. Both programs read back and restore their original word. A pass supports isolation of that word during DOS execution only. It cannot certify the second range, system VM contents or VM_Critical_Init ownership. Keep switched native writes disabled pending that evidence.
