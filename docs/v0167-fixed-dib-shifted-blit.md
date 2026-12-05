# v0166–v0167 — fixed-color resource conversion and shifted blits

## v0165 native retest
The RC_BITMAP64 change is validated by Paintbrush opening in color
without a memory warning. The log confirms repeated accepted huge
600x400 planar DDBs; desktop and paint colors correct, icons still
monochrome, speed improved but inadequate. No DIB calls (PERF DIB=0).
See handoff/evidence/v0165-native-observation.txt.

## v0166 — DIB wire contract
The Win3.0 DDK Adaptation Guide (bitmap conversion discussion,
https://www.pcjs.org/documents/books/mspl13/win/w3ddkadp/) specifies
fixed-color DIB RGB tables and output table creation by the driver.
The Win3.1 DDK palette-specific contract is described separately:
https://dos-help.soulsphere.org/ddag31qh.hlp/dispdibspalette.html
The two contracts are not interchangeable.

Fixed-color DeviceBitmapBits converts RGBQUAD input through existing
ColorInfo policy, not logical palette WORDs. RGBQUAD is B,G,R,unused;
use the policy's actual physical index mapping. Indexed 1/4/8bpp
uncompressed DIBs share the same scan loop, segmented buffers, bounds,
partial bands and target binder. Fixed-color GET builds a canonical
RGBQUAD table of 2 or 16 entries, sets biClrUsed, and uses the shared
mono color policy for 1bpp output. 8bpp output can use 16 entries.
No lpTranslate requirement on non-palette device. Preserve palette
device path, including WORD sentinels and translation. Unsupported
formats return simulation request; no 24bpp or RLE feature claims.
Retain RC_DI_BITMAP on fixed16, expected raster 0099, not RC_PALETTE.
Bounded first 12 fixed DIB call results at default trace level.

Native icon diagnosis remains a hypothesis until retest: lack of
RC_DI_BITMAP forced GDI away from the driver conversion path and may
explain the monochrome icons. Cache persistence is possible.
Native wrapper tests exercise nonidentity RGB resource DIB -> planar
DDB -> screen, indexed output and tables, mono DDB, truncated input
and existing INDEX8 tests. No new renderer or hardware-specific DIB.

## v0167 — shifted source block snapshots
Common packed-row block ROP kernel handles differing source and
destination bit alignments. Complete destination bytes are processed
using a source snapshot with one extra byte; shift and combine adjacent
bytes, no depth-specific loops. Keep chunk capacity 128 bytes (127
output plus lookahead); preserve edge bits, clipping, reverse chunk
order for overlap. Existing scalar fallback for incomplete providers.
Test all 32256 prior packed cases; new 638-pixel overlapping 4bpp
both directions, all 16 ROPs, three block reads and writes for COPY,
at most four scalar reads and two scalar writes. No measured native
frame rate claim. Planar text, masks, patterned transfers and register
traffic are further optimization candidates.

## Test next
Apply cumulative v0167 over v0165. Native build/install PET4K31.DRV.
Retain Enhanced mode/Experimental16=1/Experimental800=0; check
Paintbrush palette and toolbar, newly opened Program Manager groups
and freshly invoked warning dialog, selection dragging, exit.
If icons remain monochrome, report PALLOG and whether cache-cleared
or newly loaded icons differ (do not treat cache as proven cause).
Compare packed 256-color mode as time permits. No routine map.

Host validation: clean test-all 215 PASS reports; ASan/UBSan blit
and native-wrapper passed (LSan unavailable).
