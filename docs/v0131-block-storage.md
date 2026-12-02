# v0131 — optional block storage operations

## Why

Native v0130 links and shuts down normally, but the user reports that large
Paintbrush selections remain slow, the outline is barely/not visible while
dragging, and final placement takes seconds. No trace profile was enabled,
so these may be separate defects. The cache in v0130 removes repeated segment
quotients but not byte-by-byte function calls. This patch addresses the storage
bottleneck, not the unclassified outline problem.

## Contract

`RG_Device.read_block` and `write_block` are optional synchronous callbacks
with the existing `vram_context`, logical `rg_offset`, caller-owned buffer,
and `unsigned` count (1..65535). The caller validates capacity before access.
Providers must transfer exactly count bytes in increasing logical address
order; split internally at aperture/selector boundaries; do not retain
buffers, access padding, or change pixels outside the request. Like the
existing byte callbacks, this is a valid-storage contract, not an I/O error
reporting interface. Both initializers clear the hooks and `rg_hw_close`
clears them before discarding context. Providers opt in after initialization
(e.g. via `RG_Hardware.install_accel`); no new members in `RG_VramOps` or
`RG_Hardware` and no new required callbacks. `RG_Device` and `ET4K_Port`
internal layouts have changed: rebuild all affected objects, do not mix
old binaries. ET4K_Port constructors must initialize the two new fields
(or zero the entire structure); existing in-tree constructors do so.

The shared binary byte-row kernel uses a bounded pair of 128-byte scratch
buffers when the relevant providers offer block access (flat buffers also
work). Read source and required destination before writing each chunk;
retain row/chunk traversal direction for in-place overlap. COPY avoids a
destination read. The legacy scalar path remains for incomplete providers.
Hardware blit override precedence is unchanged. All seven byte-aligned
formats, all 16 binary ROPs, same-format only. Packed, cross-format, general
ternary/pattern, source-independent GDI brush operations and DIB conversion
are not newly accelerated here. ET4000 existing fill override is retained.
No changes to cursor handling or Win16 DDI exports.

The ET4000 backend splits blocks at 64 KiB, selects independent bank
nibbles once per span, and calls optional aperture read/write blocks. The
Win16 platform implementation uses tight volatile aperture byte loops, not
unproven word/32-bit assembly. Win16 DDB block access maps the cached
selector once per contiguous logical span and never transfers huge bitmap
padding. DOS and other backends can opt in later, with byte fallback now.
No OS-specific pointers in the shared interface. No new Win16 imports.

A 300x300 INDEX8 COPY between block-capable surfaces uses 900 logical
read and 900 write calls (128+128+44 per row), versus 90000 of each
previously. Additional platform calls occur at bank/selector boundaries.
This is a call-count reduction, not a measured speedup. Native Win16 stack
use increases by the bounded scratch and call frame. Native Watcom code
size/stack/ABI and 86Box behavior still require testing; v0130 has 2672
primary code bytes free. If the link exceeds 64 KiB, do not change the
compiler memory model globally; isolate a task-side routine or reduce code
size in a separate patch.

## Validation and next test

Full host suite 148 PASS messages; ASan/UBSan shared BitBlt suite 7 further
PASS messages. 6720 cases with blocks and the original 6720 with byte/flat
storage, seven byte-aligned formats, all binary ROPs, clipping, overlapping
80,000-byte rows, exact 300x300 call counts, incomplete-provider fallback,
ET4000 independent bank selection and boundary splitting, real Win16
wrapper host simulation crossing 256 bytes of huge-selector padding. The
first ET4000 regression run failed because the newly inserted test changed
the next test's expected read bank; restore that bank before the existing
VDD invalidation test. All tests passed afterward. No real Win16 execution
in the host environment.

Build clean. In Enhanced mode repeat selection dragging with the same
region sizes. Keep normal traces off for the speed check. If outline is
still missing, enable OpTrace=1 for a separate short session containing only
selection/drag/placement (no other drawing after preparing the canvas).
Save the log and map. If useful, compare the same operation on MS VGA to
establish expected outline behavior. FastBorder still requests GDI fallback;
no evidence yet that it explains this symptom. Do not change ROP or outline
semantics without isolating the actual operation.
