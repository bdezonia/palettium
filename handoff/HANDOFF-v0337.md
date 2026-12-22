# v0337 — Windows 3.1 live VM list

Apply over v0336. Build the matched pair.

    cd ~/dev/palettium
    sh windows/win31/vxd/build-display-test.sh

Copy build/vxd/PALDISP.386 and build/dos/PALDISP.EXE to the writable transfer floppy. Exit Windows on the stock VGA clone where PALDISP is already configured.

    COPY /Y A:\PALDISP.386 C:\WINDOWS\SYSTEM\PALDISP.386
    WIN /3

Recording begins at Sys_VM_Init. Use Program Manager to open a windowed MS-DOS Prompt. Type EXIT to close it. Open another prompt and type EXIT to close that one too. Open a third prompt and run A:\PALDISP /LIFE. Return A:\PALDISP.TXT for any verdict. No /ALL run is needed. Keep PALVDBG.386 unchanged.

The VxD records up to 64 events for eight guest lifetimes in resident memory. It never returns raw handles. Each Create_VM gets a new number, even for a reused handle. The list walk starts at the system VM, stops after 16 entries and skips VMM reentry. PALDISP compares the native membership mask against the observed lifetimes, including the incoming VM at Create_VM and retaining a departing VM through Destroy_VM. The final row samples the reporting prompt. The system is G0. The third prompt normally remains open. Suspend and resume appear only if Windows issues them. No handle reuse or suspension is required for a complete report.

DIFFERENCES means the measured list differed from the model. PARTIAL covers incomplete notifications, unavailable samples or capacity limits. Review individual rows even if the summary is partial. A row with target=out and a closed list identifies an enumeration gap. A missing callback cannot establish when removal happened. Stock PALDISP observes its own notification order, which may differ from the replacement VDD. Compare the results with the admission and cleanup assumptions in v0336 before changing the native platform.

Raw first word contains event and generation nibbles, then reuse, orphan, overlap, current VM class, reentry, changed context and closed walk. Second word contains guest membership in bits 0 through 7, total list size in bits 8 through 12, then unknown entry, target present and current VM present. The only new assembly service is the same Get_Next_VM_Handle wrapper used in palvfence.asm.
