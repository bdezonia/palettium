# v0334 — One Windows 3.1 BIOS investigation

The maintainer confirmed make check-all after pal333fix. v0333 was deliberately skipped in the VM. Its seven-byte observations are included in /ALL. This overlay applies to v0333 with or without the boundary fix. Keep PALVDBG.386 as the system-only baseline.

## One native run

    cd ~/dev/palettium
    sh windows/win31/vxd/build-display-test.sh

Copy build/vxd/PALDISP.386 and build/dos/PALDISP.EXE to a writable floppy. In the stock VGA clone with PALDISP already configured, exit Windows.

    COPY /Y A:\PALDISP.386 C:\WINDOWS\SYSTEM\PALDISP.386
    WIN /3

Open one windowed DOS prompt and run A:\PALDISP /ALL. When asked, open one more windowed MS-DOS Prompt from Program Manager. Leave it open at its prompt, return to the first and press Enter. No command in the second window. Esc cancels and restores the marker. Send A:\PALDISP.TXT even for PARTIAL. The report is replaced each run. No separate /BDA, /A, /B or /NEW runs needed. /NEW aliases /ALL.

## Reading the report

* Startup and first-window page checks retain the v0328 protocol. The paired timer and matched shell event use the v0320 protocol. Each writes a section in the same report. Timer failure does not prevent BIOS observations.
* A uses the page 7 cursor marker only in mode 3 on page 0 with a free marker and a responding mapping probe. On refusal it restores the cursor and tries passive tracking. The second range, equipment word and video save pointer are always read-only. A file handle is never held while waiting for a second prompt.
* B maps are captured at critical initialization and initialization. In addition to the inactive system PTE, the VxD checks the first DOS VM's inactive high mapping. Expected 74h means absent, access clear, both upper-bit comparisons equal and no descriptor tag. This is metadata only. No inactive alias is dereferenced.
* The two snapshot reads are independent. Each requires the qualified switched mapping. The owner fetches seven bounded blocks per stage, with zero padding. A missing stage, additional guest or early guest destruction cannot qualify a complete capture. One stage may be useful on its own.
* Each valid snapshot shows 30 video bytes, seven additional video bytes, the four-byte save pointer and two-byte equipment word. The seedShape comparison follows bios_shape in vga_text_seed.c. Changes are indexed by linear BDA offset. Expect normal cursor movement from console output. A before and after are sampled outside the marker interval.
* COMPLETE means evidence collected. Inspect actual values and differences. Equal data alone does not prove isolation. The stock VDD may initialize fields before the diagnostic receives control. Keep the native write provider disabled until qualified.

Use the evidence to determine whether the owner roster, startup bytes and text seed agree. Bundle any remaining independent checks into the next implementation milestone. The maintainer runs routine builds and tests. Always reuse PALDISP.TXT.
