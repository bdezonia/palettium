# v0168–v0170 — masked storage, VGA write mode 2, cursor row transfers

## v0167 native retest

Paintbrush and warning/error dialog colors now correct. Reported
monochrome issue isolated to existing Program Manager group icons.
Program Manager group files contain saved icon masks (Windows 3.1
Programmer's Reference Vol 4, ch 5, and Microsoft KB Q86334); these
may be stale from prior monochrome driver runs. Test a fresh icon
using File > Properties > Change Icon (reselect the executable icon)
or temporarily add a new program item, then compare. Do not delete
group files. This is a diagnostic, not a proven cache diagnosis.
References:
https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Windows_3.1_Programmers_Reference_Volume_4_Resources_1992.pdf
https://www.betaarchive.com/wiki/index.php/Microsoft_KB_Archive/86334

Performance is inadequate. Log confirms 2180 screen Pixel writes,
1327 scanline Output calls and 753 cursor shows, 66 DIB calls, first
12 return full counts, no cursor/point failures. Choose direct
framebuffer traffic improvements rather than speculative GDI patches.

## v0168 — masked logical byte provider

Optional RG_Device.write_masked_byte lets packed pixel puts and
partial-byte fills preserve unrelated bits without generic
packed-byte read/modify/write. No OS or chipset type in renderer.
Absent provider uses previous software read/modify/write. Planar DDB
provider updates plane masks directly; single pixel requires four
plane reads instead of eight and retains odd-width/selector padding.
Short packed fills use existing write_block from four logical bytes.
No change to default INDEX8 pixel dispatch.

## v0169 — actual VGA all-plane hardware write

VGA write mode 2 expands low CPU color bits across four planes,
with bit mask selecting affected screen pixels. Standard VGA
reference: Michael Abrash Graphics Programming Black Book, ch 27:
https://www.phatcode.net/res/224/files/html/ch27/27-01.html
Independent mock models all four latches, mode 0 and mode 2, map mask,
bit mask and fresh destination read for partial writes. Mode-2
transactions enable all four planes, set GC5, set mask, read latches
for partial mask, write, restore GC8=255 and validated GC5 baseline.
No cache of mutable register state across transactions, no change
to interrupt serialization or VDD policy. Arbitrary bit masks use
direct per-plane mode-0 update. Solid fill splits into at most
three constant-mask strips instead of four plane-major loops.
One pixel: 10 port writes, one aperture read, one aperture write.
640x40 aligned fill: 10 port writes, no reads, 3200 aperture writes
(v0165 16 port writes, 12800 aperture writes). All 256 logical
mask values independently tested; edges, neighbors, restores and
raw plane regression. Native emulator timing still unknown.

## v0170 — shared grouped cursor rows

Use existing read_block/write_block plus masked provider when
pixel dispatch is software and format <=8bpp; no per-format cursor
compositor. Read clipped, nontransparent row bounds in a small
aligned group, preserve only covered saved-under values, assemble
changed packed bytes and masks. Whole-byte runs use write_block,
partial bytes use masked provider, unchanged/transparent bits not
written. Persistent 80-byte scratch in cursor image avoids passing
near stack-local buffers during foreign-stack timer calls. Save all
rows before drawing, preserve caller's serialized cursor ownership
and old custom pixel/scalar paths. Four formats, 40 clipped cases,
moves and transparent neighbor modification; real VGA mock
32x32 cursor uses 512 aperture reads/512 writes for save and draw,
512 writes for hide without reads. User's actual cursor shapes vary.

## Next test

Apply v0170 over v0167; build/install PET4K31.DRV, same Experimental16
profile and Enhanced settings. Check Paintbrush brush/freehand
responsiveness, moving cursor, text/menus, filled and outlined
shapes, selection dragging; normal exit. Reselect one existing
Program Manager icon and compare with newly loaded icon. If still
monochrome report whether Change Icon dialog itself is colored.
Keep ordinary fixed16 RASTER=0099. No map unless automatic audit
fails; native timing and actual latch behavior still need validation.
No DOS switching.

Host validation: final full test-all 217 PASS reports; ASan/UBSan
cursor, VGA and native-wrapper pass (LSan unavailable).
