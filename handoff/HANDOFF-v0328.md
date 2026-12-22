# v0328 — Windows 3.1 BIOS instance data

The v0327 report showed 1666 and 244C at each guest stage. The maintainer confirmed normal exit. The lock request succeeded, yet the high system entry remained nonpresent while the guest was current. The inference that two writable physical pages must be visible simultaneously was too strong.

## Retail evidence

All offsets below are hexadecimal file offsets in the supplied 544789-byte WIN386.EXE identified in docs/v0312-retail-update-soon.md. The W3 directory at 6800 identifies WIN386 and VDDVGA. The VMM service table at 1AEAC uses code offsets relative to A800.

* Service 0061h at C90C reads CR3 at C943. Given a present directory entry it copies raw PTEs at C98B. A missing directory entry takes the zero-fill and failure path at C998. Thus a successful copy of a nonzero entry with bit 0 clear is meaningful.
* Service 0063h at BB37 has success paths that skip the page lock increment at BD93. In particular BC75 checks a configurable lower bound. A successful call alone cannot prove continuous PTE visibility.
* At F64C the VMM exchanges a per-page VM pointer. For a changed owner it loads the old and new page tables at F65B and F65E. F670 clears bits 0–2 of the old entry with F8h and F674 sets those bits on the new entry with 07h. The VMM reloads CR3, checks the range count and old dirty bit, conditionally saves ranges at F6D3 onward and restores the incoming VM's bytes at F709 onward. This path can separate VM data while reusing a physical frame.
* A different nonpresent encoding appears at EF99–EFA8. The VMM stores an encoded descriptor offset with A00h set. BCD9–BCEE tests mask E00h and treats the upper bits as a descriptor offset. Upper-bit equality by itself never proves frame identity.
* VDDVGA issues four VMM 00A6h calls with zero flags at 3A0F9, 3A10B, 3A11D and 3A12F. The five-DWORD instance records at 3AC54, 3AC68, 3AC7C and 3AC90 each start with two zeros and end with 200h. Their linear start and byte count pairs are 449h/30, 484h/7, 4A8h/4 and 410h/2 (counts decimal). The first two coincide exactly with PAL_VgaBiosData. The last two cover the video save pointer and equipment word. Registration alone gives no permission to overwrite them.

See David Thielen, Writing Windows Virtual Device Drivers (1993), Instance Pages and _AddInstanceItem, printed pages 41 and 174. https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf#page=193

## One native observation

Apply over v0327. From the Ubuntu Watcom environment run

    cd ~/dev/palettium
    sh windows/win31/vxd/build-display-test.sh

Copy build/vxd/PALDISP.386 and build/dos/PALDISP.EXE to the transfer floppy. Exit Windows in the stock-VGA clone where PALDISP is already configured. Run

    COPY /Y A:\PALDISP.386 C:\WINDOWS\SYSTEM\PALDISP.386
    WIN /3

Open one windowed MS-DOS Prompt and run

    A:\PALDISP.EXE /BDA A:\PAL328.TXT

Return A:\PAL328.TXT for either OBSERVED verdict. The diagnostic removes the v0327 page lock and reads only mapping metadata. It samples system high and low at Sys_VM_Init and compares the inactive system PTE at each guest stage with both the earlier reference and the current guest. The leading hex digit describes startup. Each following digit carries access bits clear (1), upper bits equal startup (2), upper bits equal guest (4), and descriptor tag (8). 1777 with 244C throughout is consistent with the instance-switch path. No code dereferences the absent alias or authorizes a BIOS write. A v0327 client requires its matching older driver. Use both new files.

## Next decision

Use the observation to design instance registration for the future guest-capable VDD. Registration must occur at the appropriate initialization boundary with resident descriptors. The stock clone already supplies the registrations, so PALDISP must avoid registering duplicates. Guest writes still require an initialized instance and a stable current guest mapping. Keep the v0309 PALVDBG.386 system-only reference.
