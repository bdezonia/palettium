# v0326 — separate BIOS page observations

The v0324 report returned code 5 at VM_Critical_Init, VM_Init and DOS. That code combined two high mappings. The boot log showed VGA.DRV loaded. Apply this overlay over v0325, which includes the PALDISP master build inventory fix.

    cd ~/dev/palettium
    sh windows/win31/vxd/build-display-test.sh

Copy build/vxd/PALDISP.386 and build/dos/PALDISP.EXE to A: in the stock-VGA clone with the existing PALDISP device entry. Exit Windows to DOS and run

    COPY /Y A:\PALDISP.386 C:\WINDOWS\SYSTEM\PALDISP.386
    WIN /3

Open one windowed MS-DOS Prompt from Main and run

    A:\PALDISP.EXE /BDA A:\PAL326.TXT

Send A:\PAL326.TXT for any verdict. Keep v0309 PALVDBG.386 as the separate system-only baseline.

Each stage records the current VM identity, system and DOS guest high page-zero aliases, and low page zero of the current VM. Each lookup is repeated independently. A zero PTE, nonzero absent PTE, failed query, invalid alias, unstable sample and read-only or writable mapping are distinct. Comparisons report same or different only for present, stable frames. Unknown comparisons remain diagnostic evidence. The probe reads mapping metadata only. PASS requires distinct high mappings, writable guest, matching low frame and access class for the current system or guest, and the DOS guest current at query. OBSERVED means the detailed fields are needed. The captured results guide the next initialization choice. An absent high mapping alone cannot establish the contents or ownership of guest BIOS bytes.

The v0324 query remains available to older clients. A v0326 client requires the updated driver for the three-way comparison. Native compilation and testing are left to the maintainer.
