# v0324 — read-only DOS guest BIOS page observation

Apply over v0323. On the Linux host with Open Watcom run

    cd ~/dev/palettium
    sh windows/win31/vxd/build-display-test.sh

Copy build/vxd/PALDISP.386 and build/dos/PALDISP.EXE to the transfer floppy. In the stock-VGA Windows 3.1 clone used for v0320, exit Windows to DOS and run

    COPY /Y A:\PALDISP.386 C:\WINDOWS\SYSTEM\PALDISP.386
    WIN /3

Use the existing Device=PALDISP.386 entry. Open a single windowed Main → MS-DOS Prompt and run

    A:\PALDISP.EXE /BDA A:\PAL324.TXT

Return A:\PAL324.TXT for any verdict. The /BDA switch selects v0324. The original command with only a path still selects the v0320 timer test. Keep the separate v0309 PALVDBG.386 reference.

The observer tracks the latest DOS guest from Create_VM, forgets it at termination or destruction and resets the samples on handle reuse. VM_Critical_Init and VM_Init each save a result. The requesting DOS guest obtains those results and a third live sample. Each sample checks the VMCB high aliases and reads both page-zero PTEs twice. A pass requires both pages present, guest writable, frames distinct and mappings stable within each sample. Only result codes reach DOS. The probe never reads or writes the BIOS data bytes. Its comparison covers the guest and system VM in this one-window experiment.

Three codes of 1 qualify the observed mapping prerequisite. An early failure and a later success identify a timing constraint for the guest initialization design. This experiment does not establish writable access by performing a store, or enable guest admission in the system-only VDD. The native build and run are pending.
