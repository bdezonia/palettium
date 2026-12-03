# v0139 — staged planar memory DDB addressing

**Superseded small-layout assumption in v0141.** Native v0140 VGA.DRV
GetBitmapBits returns row-interleaved bytes, and the final historical
DDK guide labels the plane-sequential diagram in the April pre-release
as an EGA-facing format, not independent proof of small RAM layout.
v0141 changes the staged small adapter to row-interleaved. See
[v0141 reference reconciliation](v0141-vga-reference-colors.md).
The notes below preserve the original v0139 hypothesis and tests.

v0138 establishes GDI 1 bit x 4 planes vs shared packed INDEX4. v0139
implements a separate, host-tested Win16 memory DDB provider. It is not
linked into the native driver; live mono/INDEX8 DDB paths remain unchanged.

## Historical layout evidence

Microsoft Windows 3.0 Device Driver Adaptation Guide, April 1990
pre-release, chapter 12 pp. 12-23 through 12-26 (PDF pp. 351–354):
https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.0/Windows_3.0_DDK_Pre-Release/Device_Driver_Adaptation_Guide_Version_3.0_19900401.pdf#page=351

The BITMAP description gives a word-aligned byte pitch per plane and
bmWidthPlanes = pitch * height. The original v0139 interpretation of the diagrams distinguished
complete consecutive planes in small bitmaps from four-plane-row
groups in huge bitmaps. The small interpretation was not established
and is superseded as noted above.
This is historical DDK evidence, not yet verified against Win3.1 GDI
live operands. Do not confuse the DDB RAM format with VGA VRAM, a packed
4bpp DIB, or the packed INDEX4 logical software format.

For four planes, let s = bmWidthBytes, h = bmHeight, p = plane,
y = raster row, b = byte within a plane row.

- Small: selector from bmBits; offset = low word of bmBits +
  p*s*h + y*s + b. All four planes must fit in one selector.
- Huge: candidate interpretation of bmScanSegment = full raster rows
  per selector. Let n = bmScanSegment. Selector = base +
  floor(y/n)*bmSegmentIndex; offset = (4*(y mod n)+p)*s+b.
  bmFillBytes = 65536 - 4*n*s. All four plane rows stay together;
  selector padding is never exposed. Start at offset zero.
- Accept only memory bmType=0, 4 planes x 1 bit, positive signed
  geometry, even pitch and aligned address, adequate stride,
  consistent bmWidthPlanes, bounded selector arithmetic. Reject malformed
  layouts without changing an already prepared mapping. Reject other
  huge conventions until proven; no selector probing or dereference
  in portable code.

The provider exposes a packed INDEX4 RG_Device via byte callbacks,
using an explicit caller-owned selector/offset byte I/O context. Plane
p maps to raw index bit p; within a plane, bit 7 is the leftmost pixel.
This is an internal mapping, not a validated Win16 physical-color
DWORD or Windows color ordering. Preserve unused tail bits, odd-width
low nibble, row and selector padding. No banked hardware access or
code copied from the reference driver. No native segment growth except
the same-width build marker update. No change to native mode advertisement.

## Tests

C89 host regression covers raw selector and offset oracles for small
and huge DDBs, whole backing store comparison to independently built
physical bytes, reverse pixel reads, odd widths and padding, exact
64 KiB and overflow limits, malformed headers and old adapter rejection.
640x480 and 641x480 fixtures cross two selector boundaries. No native
Win16 runtime evidence: do not activate planar Windows modes yet.

Next: confirm actual Win3.1 GDI small and huge DDB layout and physical
color encodings (prefer a read-only probe of VGA.DRV first), then
bridge DRAWMODE/objects and remaining DDI paths in small steps.
Carry forward v0138 measurement policy, S3 milestone, Paintbrush and
planar scalar I/O backlog. Native fallback remains v0136.
