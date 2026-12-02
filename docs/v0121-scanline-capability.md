# v0121: Advertise mandatory scanlines; isolate public GDI point dispatch

## Native evidence from v0120

Normal drawing works. Flood fill noticeably faster, still slower than MS VGA.
Spray white/red on black remains invisible. Point counters (PixelTrace=1)
show exactly 1 Pixel read, 0 writes, 480 ScanLR calls, all on screen; zero
failures. Cursor rejects/mismatches zero; normal shutdown. No evidence that
spray reaches Pixel at all. Keep the v0120 renderer and cursor changes.

## Correction

GDIINFO.dpPolygonals lacked PC_SCANLINE (0x0008), despite existing OS_SCANLINES
support. The Microsoft DDK requires this capability for display drivers:
https://www.pcjs.com/documents/books/mspl13/win/w3ddkadp/ (Polygonal Drawing,
Display Driver Checklist); Windows 3.1 overview:
https://dos-help.soulsphere.org/ddag31qh.hlp/dispoutput.html .
Advertise 0x000A (rectangle + scanline). Log GDIINFO POLYGONALS at Enable.
This is a documented defect, not proof of the spray cause. No other capability
changes, no change to raster algorithms, objects, palette or hardware path.

## Enhanced-only native test

Apply patch over v0120; verify checksums; run test-all; rebuild with
`sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv`. Copy freshly built
PALWIN31.DRV into VM; keep v0120 fallback. Keep PixelTrace=1, other settings
unchanged. Start Enhanced, repeat black canvas with white/red spray and a
brief pencil/flood-fill smoke test. Exit cleanly and save PALBOOT.TXT. Expected
GDIINFO POLYGONALS=000A. If spray works, stop this investigation and confirm
no regressions. If not, run the optional PALPIX test separately so its point
calls are not mixed with the spray test. No Standard run needed.

## Optional native public API probe

`sh windows/win31/build-palpix.sh` builds tests/exes/PALPIX.EXE. Copy to VM and
run from Program Manager in a fresh Enhanced session with PixelTrace=1.
Three dialogs: device caps, ordinary 32x32 compatible DDB, and 320x240 DDB.
For each DDB, clear black, SetPixel red and white, GetPixel readback, check
untouched neighbor, and compare a single-pixel WHITENESS PatBlt. Large DDB
points are near bottom to exercise a later selector at 8bpp. PASS=1 means
all API results and readbacks match nearest colors. PASS=0 means inspect raw
hex values; not necessarily a driver defect. Capture dialogs and separate log.
Probe is a standalone Windows app, not a driver or Paint-specific fix. No
explicit screen writes (apart from normal dialog UI). It can run against
stock VGA for comparison if necessary; not required for first test.

## Validation

Host test-all exited zero (123 PASS messages); capability regression checks
exact 0x000A. No Watcom or 86Box here; the standalone probe is source-only and
not built or executed yet. Its results are independent of the host DDI tests.
