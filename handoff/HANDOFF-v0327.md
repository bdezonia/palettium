# v0327 — locked system BIOS page reference

v0326 reported 244C at VM_Critical_Init, VM_Init and DOS. The guest was current and its writable high and low mappings agreed. The system high PTE was nonzero with the present bit clear. The physical comparison was unresolved.

Apply this overlay over v0326. From the Ubuntu Watcom environment run

    cd ~/dev/palettium
    sh windows/win31/vxd/build-display-test.sh

Copy build/vxd/PALDISP.386 and build/dos/PALDISP.EXE to the floppy. Use the stock-VGA clone with the existing PALDISP device entry. Exit Windows to DOS and run

    COPY /Y A:\PALDISP.386 C:\WINDOWS\SYSTEM\PALDISP.386
    WIN /3

Open one windowed MS-DOS Prompt from Main and run

    A:\PALDISP.EXE /BDA A:\PAL327.TXT

Return A:\PAL327.TXT for any verdict. Then type EXIT and exit Windows normally to exercise cleanup. Report any startup or exit problem. Keep the separate PALVDBG.386 baseline.

## Diagnostic scope

At Sys_VM_Init, PALDISP checks that the system VM is current and requests one lock on its high linear page zero. It reads the system high and low mappings twice after the lock. Matching present frames and access bits establish the reference. The diagnostic retains the lock for the Windows session and releases it at Sys_VM_Terminate with System_Exit as fallback. A failed initial comparison triggers immediate release. No BIOS data is written.

For each DOS stage, PALDISP checks the live system high alias and frame against the locked reference, and independently compares the guest and low mappings. A missing live system mapping prevents PASS even with a saved reference. A changed reference invalidates subsequent comparisons. The four hex digits of System reference give overall status, critical init, init and DOS. 1111 means all verified. PASS additionally requires distinct system and guest frames, a writable guest page and consistent current low mappings. A successful observation qualifies only this one-guest experiment. Guest BIOS writes remain gated in the separate driver.

The supplied Windows 3.1 WIN386.EXE contains the single-page, zero-flags 0001:0063 call at file offset F25Bh, with a 12-byte stack cleanup and EAX status. Calls at 16106h and 16115h show the paired 0063h and 0064h paths. The diagnostic packer verifies both new assembly envelopes. The actual Watcom build and Windows behavior require the local run.
