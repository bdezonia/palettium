# v0369 Timer-only text capture

Apply over v0368 in the existing disposable Windows 3.1 Enhanced mode 86Box lab. Use non-sensitive content.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-dos

Copy build/dos/PALDISP.EXE and tests/exes/PALGRAB.EXE to writable A:. Keep PALPM.386, PALVDBG.386 and SYSTEM.INI unchanged.

In a windowed MS-DOS Prompt run CLS then A:\PALDISP /TICK. At the SPACE prompt switch to Program Manager and run A:\PALGRAB.EXE /TICK. Leave it open and unminimized. Return to the actual DOS prompt and press Space once. Leave DOS active for about 18 seconds plus floppy time until TICK DONE or INCOMPLETE. Wait two seconds then switch to PALGRAB and close it with Alt+F4. Return A:\PALDISP.TXT. Esc before Space cancels. If warned of a changed vector close that DOS window.

v0368 delivered all four background updates, three labels in order, both lowercase markers, restored=1 and no errors. The /TICK parent temporarily chains INT 1Ch on its private stack with interrupts masked. The /COMPUTE child writes the same three labels directly to B800 row 21 for 110 ticks each and restores the row. Its inner loop reads only the BIOS tick word and counts iterations. No DOS idle, keyboard polling or frame upload occurs in that loop. The parent still requires an active DOS helper and the existing PALPM lab. This test does not establish general VDD capture.

A changed text image is frozen for nine checksum slices of up to 1024 bytes and 31 transfer slices of at most 48 fragments each. The single PALPM slot is unavailable between the first and last fragments, so empty polls are expected. After verified vector restoration the parent finishes any frozen pending upload outside the handler and reports drained=1 in that case. No additional screen sample is taken. The earlier WATCH, LIVE, BUSY and SNAP paths remain available.

Look for installed=1 child=0 ticks>0 restored=1 error=0, background delivery, markers=3 transient=7 ordered=3 and failures=0. Child 7 indicates the wrong video mode and 8 a stalled tick counter. Use the viewer summary to judge receipt. TICK DONE only reports sender completion. A focused host C model checked bounded transfer slices, a mid-upload screen change, checksum verification, final padding and unchanged suppression. Native assembly, timer interrupt latency and Windows scheduling require the VM.
