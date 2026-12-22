# v0320 — native VM timers for windowed updates

The maintainer passed the v0319 session tests. v0320 adds a resident timer provider and a native test of two simultaneously live deadlines. Keep the tested v0309 PALVDBG.386 as the native system-only reference.

## Build and install

Apply this overlay over v0319. From the Ubuntu Open Watcom environment, run

    cd ~/dev/palettium
    sh windows/win31/vxd/build-display-test.sh

Use the same Windows 3.1 stock-VGA clone where v0318 PALDISP passed. Exit Windows to DOS. Copy build/vxd/PALDISP.386 and build/dos/PALDISP.EXE to the transfer floppy as A:\PALDISP.386 and A:\PALDISP.EXE. With that floppy in the VM, run

    COPY /Y A:\PALDISP.386 C:\WINDOWS\SYSTEM\PALDISP.386
    WIN /3

Reuse the clone's existing PALDISP device entry. In Main, open MS-DOS Prompt and leave it windowed. Run

    A:\PALDISP.EXE A:\PAL320.TXT

Leave that prompt active until the result prints. Send A:\PAL320.TXT. The client prints its v0320 banner and records the ticket, stage and callback order. A pass has a nonzero ticket, Stage=3, ShortFirst=1, LongAfter=1 and the shell acknowledgment. The probe arms a 40 ms VM execution timer before a separate 5 ms timer for the same guest. Each has its own ticket. Only the 5 ms callback followed by the 40 ms callback qualifies for display delivery. An inverted order fails. Guest suspension or destruction cancels remaining timers. No elapsed wall-clock accuracy is asserted. Both timeout values are diagnostic inputs.

## Resident path

The VDD and diagnostic use the same cdecl VMM bridge with VM, ticket and interval arguments. A guest-capable platform can select pal_vdd_vm_updates and a nonzero ordinary_ms. The runtime installs the reflected keyboard-status hook at Init_Complete only for that provider. Expiry resolves the live guest and matches its session ticket. Native deadline replacement, publication, cancellation and claiming use short interrupt guards. A check owns its ticket while reading the private text state so nested keyboard input cannot arm another timer during capture. Check and shell work occur outside the deadline guard. The platform's existing serialization contract still covers guest storage, mode switches and teardown.

The focused Linux test exercises these C entry points with VMM primitives replaced by controlled endpoints on both VGA and ET4000AX. It drives an ordinary-to-early replacement, fourth-poll cancellation, stale expiry and VM mismatch, shell acknowledgment, clean rearm and a private text write with no subsequent hint. To run it separately

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters tests/exes/video-registers-test
    ./tests/exes/video-registers-test --windowed-update

The Win3.1 diagnostic uses the stock VDD's DOS window. The selected native Palettium platform still supports only the system VM. After the two-timer result, advance the guest-capable native platform, beginning with its DOS VM lifecycle and private backing for one text-mode guest. A real input hint, Palettium-owned DOS display state and a matched grabber are still required for end-to-end native qualification.
