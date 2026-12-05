# v0163–v0165 — large planar DDB negotiation and faster storage

## v0162 evidence

First native mode-12 desktop and shutdown passed. User reports Paintbrush
out-of-memory warning followed by monochrome interior/palette, desktop
and frames colored, extremely slow. GDIINFO RASTER=0011 excludes
RC_BITMAP64 (0x0008), which supports >64 KiB compatible bitmaps.
A 640x480 four-plane bitmap is 153600 bytes (a 1-plane monochrome
one is 38400). VGA.DRV reference (v0140) advertised raster=46D9 including
RC_BITMAP64. Missing capability is a concrete likely cause of fallback,
not yet proof of the complete diagnosis.

## v0163 — GDI bitmap negotiation

Retain the existing RC_BITMAP64 bit for both display profiles. Fixed16
still does not advertise RC_PALETTE or RC_DI_BITMAP; expected raster=0019.
The shared binder already handles row-interleaved planar DDBs and
selector-crossing 4-plane rows. New actual Win16 wrapper test uses
640x480, three selectors, 204 rows per full selector, 256 padding bytes;
tests both boundaries, final pixel, raw bytes, padding and screen blit.
Native trace emits bounded PLANAR HUGE metadata on first accepted huge
headers. Existing bitmap rejection records include full raw header.

## v0164 — VGA hardware fast paths

Plane-major solid COPY fill selects each read/map-mask plane once per
rectangle. Interior complete aperture bytes write directly; clipped
edge masks preserve neighbors. No latch tricks, register cache, extra
write-mode changes, or depth-specific GDI code. 640x40 aligned fill
in independent VGA mock uses 16 port writes, 12800 aperture writes,
zero reads. Grouped block read/write selects one plane for each
complete group span; 128 logical bytes transfer with 8 port writes,
128 aperture accesses and no dest reads on write. Scalar path handles
partial groups. Preserve last pixel, reject invalid ranges before I/O.
All hooks attached through RG_Hardware.install_accel.

## v0165 — shared packed and byte-aligned row kernel

Generalize existing raw byte ROP/block kernel to 1/2/4bpp when source
and destination align to the same bit position. Complete interior bytes
batch using existing bounded block callbacks; scalar edges and mismatched
alignment use shared pixel ops, correct horizontal/vertical overlap order.
The 16-color DDB provider also exposes grouped block access, with same
four-plane codec as VRAM, bounded to complete 8-pixel groups within
each logical row. Odd-width tail, plane padding and huge selector padding
remain preserved. Wide solid byte spans use write_block where available.
No new per-depth renderer. All ten formats benefit as applicable.
Independent packed oracle covers 32256 cases, all 16 ROPs, flat/block/
scalar routes, all alignments, clipping, overlap and padding.

Native performance still must be measured. Misaligned blits and many
single-pixel / complex ternary operations remain scalar; do not claim
physical hardware speedup. Future plane-aware acceleration can use
existing hardware overrides. No DOS switching experiment here.

## Test procedure

Build/install PET4K31.DRV as usual. Keep Experimental16=1,
Experimental800=0 and existing 512 KiB Enhanced OEM settings.
Confirm mode-12 desktop and normal shutdown; open Paintbrush, check
whether warning disappears, actual color palette, filled and outlined
shapes, select/drag/place and normal text. If Paintbrush still opens
monochrome, report whether Image Attributes can select color.
Compare qualitative responsiveness, not precise hardware speed.
Send PALLOG.TXT and observations/screenshot if unresolved. Expected
v0165 marker, GDIINFO RASTER=0019 and accepted PLANAR HUGE records;
no map unless a build or capacity audit fails. Keep v0159 packed fallback.

Host validation: full test-all passed (210 PASS reports); planar,
native-wrapper and blit ASan/UBSan pass. See handoff/evidence.
