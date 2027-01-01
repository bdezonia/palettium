# v0365 Timed cooperative DOS updates

Apply over v0364. Use the existing isolated Enhanced mode PALPM machine.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-dos

Copy build/dos/PALDISP.EXE and tests/exes/PALGRAB.EXE to writable A:. Leave PALPM.386, PALVDBG.386 and SYSTEM.INI alone.

In one windowed MS-DOS Prompt run A:\PALDISP.EXE /LIVE. Wait for the SPACE prompt. Without pressing Space, switch to Program Manager and run A:\PALGRAB.EXE /LIVE. Leave the viewer open and unminimized. Alt+Tab to the actual DOS prompt and press Space once. Keep DOS active until DONE. Switch to PALGRAB, wait two seconds and close it with Alt+F4. Return A:\PALDISP.TXT even if incomplete. No F5. If the viewer fails to start, Esc cancels the waiting DOS sender.

v0364 received two verified captures with F5=0 and failures=0. v0365 keeps /SNAP and /DOS. Only /LIVE enables the 350 ms viewer timer. The sender waits for Space after publishing a baseline, then prints and captures ten lines, yielding with INT 2Fh AX=1680h between frames. This exercises the current single-slot lab provider. It cannot follow arbitrary programs after PALDISP returns. No resident hook or stock VDD call.

Only the baseline uses the report for its checksum. Later frames encode sequence, initial checksum and normalized frame checksum in unused DAC entries 240 through 244 of the transmitted copy. The sender uses only DAC 0 through 15 for display. No hardware palette writes. During upload the slot may be unavailable. The viewer retains its last verified copy and retries on the next tick. Stage 6 indicates a non-increasing sequence. Stage 14 includes invalid live metadata. The last received frame stops the timer.

Ideal results are DOS sent=10/10, captures=11 including baseline, accepted=10, background=10, last=10, mask=3FF and failures=0. Each mask bit corresponds to one accepted update starting at bit zero. Background counts updates when GetActiveWindow differs from the viewer. Empty polls may coincide with uploads. Painted counts positive row results on immediate updates only. Occlusion can suppress actual painting. Re-exposure paints from the saved copy. Native timing and paint still require the VM. The adapted host provider with stub UI passed ten frames, interrupted uploads, corruption, retry and duplicates.
