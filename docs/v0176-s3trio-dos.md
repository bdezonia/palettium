# v0174–v0176: S3 Trio64 (86C764) first chipset milestone

Native v0173 ET4000AX baseline: functional tests fine, largest brush
strokes faster, selection dragging improved but still behind cursor.
Deferred performance investigation: representative dragging trace,
alignment-aware VGA copies, and future chipset acceleration. Do not
introduce shadow video memory or extra GDI engines speculatively.

The second chipset is original S3 Trio64, not Trio32, V+, V2 or ViRGE.
Expected ID 8811h and revision below 40h. No changes to the ET4000AX
driver binary or Windows activation path in this batch.

## v0174 — identity and memory report

An index-only CRTC snapshot reads chip ID and revision (CR30/2D/2E/2F)
and firmware-populated memory configuration CR36. The selected color
or mono index is restored. No CRTC data writes, mode attempts or VRAM
access on INFO. Reported memory is not an alias-probed physical size.
Original Trio64 supports 1/2/4 MiB using CR36[7:5] values 6/4/0.

## v0175 — banked packed INDEX8 backend

New hardware/s3/trio64/s3trio.c implements existing RG_Hardware.
Explicit original S3 BIOS candidate 69h, legacy INT 10h AH=00h
(no VESA BIOS Extensions). BIOS mode readback plus CRTC/S3 checks
must establish 640x480, 640-byte pitch, packed Enhanced mapping,
8-bit color, and the A000 64KiB bank window. Refuse incompatible
firmware instead of guessing. Validate identity before extension unlock.
After a mode attempt, restore text mode even on failure. The initial
surface exposes only 307200 visible bytes, not offscreen memory. CR31
enables CPU base address; CR35/51 legacy selectors are cleared before
selecting pages via CR6A so bank zero is unambiguous. A single read/write
bank is selected and block transfers split at 64KiB boundaries.

The RG_Device renderer is unchanged: pixel, line, fill and blit use
software defaults. Optional read/write blocks and VGA palette are
storage facilities, not graphics-engine acceleration. No S3 hardware
commands, MMIO or linear addressing yet. Future S3 and ET4000 storage
commonality can be extracted after native evidence; no speculative
ET4000 refactor during this chipset bring-up.

## v0176 — DOS test

Use a separate recoverable 86Box VM or a cloned configuration, not
Windows running or the working ET4000AX installation. Select original
S3 Trio64 (e.g. Diamond Stealth64 DRAM PCI/VLB appropriate to the machine
bus, or Phoenix PCI) with 1 or 2 MiB configured.

Linux build from repo root:

    sh dos/build-s3trio.sh

Copy build/dos/S3TEST.EXE to DOS. Run:

    S3TEST INFO
    S3TEST DRAW

INFO is read-only except index selection; DRAW is an explicit mode
experiment from DOS text mode 03h. It validates all five visible
banks by distinct first/last byte markers before drawing 256
color swatches, a shared overlapping copy and two white diagonals.
Q restores DOS. If it refuses, send PALS3.TXT regardless; no attempt
to retry different mode values or bypass validation. The log records
the ID, reported VRAM, stage reached, raw mode registers, bank checks,
and restored mode. INFO and DRAW each overwrite PALS3.TXT; preserve
INFO separately if DRAW cannot be run. A screenshot is useful.

## References

- S3 Incorporated, *Trio32/Trio64 Integrated Graphics Accelerators*,
  DB014-B, March 1995: chapters 7, 11, 15 and system extension register
  descriptions. <https://www.bitsavers.org/components/s3/DB014-B_Trio32_Trio64_Graphics_Accelerators_Mar1995.pdf>
- HP technical reference manual, p.44, extended BIOS mode table for
  the related Trio64V2: mode 69h candidate. This is corroborating
  firmware-family evidence only, not proof of the original 86C764
  ROM's behavior. <https://device.report/m/0adae7c74e4a9857050dbc5124ffbeaaeee50e747520f748078be54c7091e721.pdf#page=44>
- S3 Incorporated, *Trio64V+ Integrated Graphics/Video Accelerator*,
  DB018-A, July 1995, CR6A legacy-bank fallback, CR38/39 keys.
  <https://www.bitsavers.org/components/s3/DB018-A_Trio64V%2B_Integrated_Graphics_Video_Accelerator_Jul95.pdf>

## Next

Actual DOS/86Box identity, layout and visible bank evidence first.
Then native accelerated rectangle fill / BitBlt experiments with
bounded engine-idle handling and shared software fallback. Do not
expose S3 to Win3.x Enhanced mode without chipset/platform VDD policy.
First Windows driver target PS3T6431.DRV (existing naming plan).
