# v0140 — Win16 VGA.DRV reference probe

The v0139 staged planar DDB provider is deliberately not linked into the
driver. PALVGA.EXE is an independent public GDI API diagnostic, designed
to produce observations on Microsoft's VGA.DRV before native planar
Palettium activation. It does not replace or load PALWIN31.DRV, install
drivers, program hardware, access VRAM/ports, inspect selectors or call
private DDI functions.

## Build and run

From repository root with the existing Open Watcom environment:

    sh windows/win31/build-palvga.sh

Copy tests/exes/PALVGA.EXE into the recoverable Windows 3.1 86Box VM.
Boot with Microsoft's VGA.DRV (640x480x16), not PALWIN31.DRV. Use 386
Enhanced mode only. In Program Manager File / Run, launch PALVGA.EXE.
The probe runs automatically, then a dialog reports that the file
C:\PALVGA.TXT was saved. Dismiss the dialog and copy that text file out
of the VM. No screenshot or clipboard operation needed. A fresh run
replaces the previous PALVGA.TXT; check the v0140 build marker and report
trailer. If the probe gives an incomplete report, send it anyway.
No native Palettium build or smoke test required (only its marker
changed). Restore the prior driver/configuration as desired after test.

## What it records

- SYSTEM.INI boot display.drv, GetWinFlags, screen size, planes, bits per
  plane, color count, raster capabilities. Refuses non-4x1 display
  modes instead of making assumptions about their memory format.
- Sixteen ordinary RGB COLORREFs (BGR hex integer representation), and
  GetNearestColor results on the screen DC. No screen drawing.
- 19x3 compatible bitmap; GetObject public BITMAP metadata. Clears
  private memory bitmap, writes three distinguishable sequences using
  SetPixel, reads every pixel with GetPixel and logs the returned RGBs
  and any SetPixel mismatch. Pattern color index =
  (x + 5*y + floor(x/16)) mod 16. Deselect before GetBitmapBits;
  request pitch * 3 * 4 bytes, bounded to 240 with guard bytes.
  Report count and raw hex buffer, including padding; short copies are
  not considered complete.
- 640x480 compatible bitmap, public metadata, BLACKNESS clear, then
  color samples in rows 0..2, 203..205, 407..409, 477..479.
  These cross the staged v0139 full row selector boundaries (assuming
  per-plane stride 80 and 204 rows/selector). Read all 19 columns per
  row, copy each group to the small bitmap using SRCCOPY, then compare
  RGB readback and log the small crop's raw public DDB bytes. Only
  285 SetPixel calls in the successful run, not a full-screen per-pixel
  gradient. A color mismatch or short small copy still allows the huge
  observations if selection is safe. Report incomplete/different
  rather than discard evidence.
- Close private DCs and delete bitmaps; release screen DC. Flush report
  at checkpoints, close before completion dialog. No timings or
  acceleration claims.

## Limits and next steps

The observable GetObject BITMAP is the public SDK structure, not the
32-byte private DDI header. GetBitmapBits might normalize storage;
it does not prove native DDI plane ordering, huge selector placement,
physical COLORREF DWORD encoding or whether GDI keeps this bitmap in
video memory. The huge part uses GDI read/crop operations only, not a
huge far buffer. Reference docs: Windows 3.1 SDK Programmer's Reference,
Vol. 2, CreateBitmap description, pp. 73–75
(https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Microsoft_Windows_3.1_SDK_1992/PC28916-0492_Programmers_Reference_Volume_2_199204.pdf#page=80);
Windows 3.0 DDK Adaptation Guide layout diagrams cited in v0139.
Use evidence with DDK documentation and later controlled native
Palettium instrumentation; avoid undocumented pointer inspection of
Microsoft's display driver.

Host simulation of actual PALVGA source exercises full report, crops,
nonplanar refusal, short GetBitmapBits, differing RGB readback, allocation
failure and resource cleanup. It is not a validation of Microsoft GDI.
Native Watcom build/run pending user test. The next patch should use the
returned report to pin down public plane significance and colors, then
continue native DDI physical color/object adaptation, retaining v0136
native Windows baseline and v0138 emulator-vs-real-hardware limitations.
