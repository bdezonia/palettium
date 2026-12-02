# v0129: shared raw byte-row BitBlt

The v0128 Enhanced-mode test is our stable native baseline. File Manager
text is much snappier, Write/Notepad repeat is better than acceptable;
menu improvement uncertain. Counters are not elapsed-time measurements.

## Change

A raw same-format binary ROP is independent per storage bit, so complete
bytes can be processed directly for INDEX8, INDEX16, RGB555, RGB565,
RGB888, XRGB8888 and ARGB8888. The existing INDEX8 row kernel is shared
by these seven formats. Storage padding bits within a pixel (e.g.
RGB555 and XRGB8888) retain their existing raw ROP semantics. The packed
1/2/4-bit path is unchanged. Semantic format identity remains required;
this is not a color-conversion operation.

The callback-to-callback COPY case avoids per-byte storage selection,
destination reads and ROP selection. Both native screen and native DDB
storage use byte callbacks. Copy traverses in the existing row overlap
direction, reversing byte order within a reverse row. Distinct-device
shared-storage aliasing is not a new guarantee. Existing flat memmove
and memset paths are preserved. Offsets and byte counts remain wide
(in particular a Win16-valid 20000-pixel 32bpp row needs 80000 bytes).
Flat size_t casts rely on the existing rg_init capacity check. No new
segmented pointer arithmetic, driver-specific code or hardware APIs.
Hardware blit overrides still take precedence. Other binary ROPs use
the shared byte loop; no changes to ternary patterned, mask-conversion
or explicitly translated blits.

## Tests

6720 byte-row differential cases: seven formats, sixteen ROPs, six
storage/alias routes, ten geometries. Full storage byte comparison
against an independent bitwise oracle includes row padding and raw
RGB555/XRGB padding bits. Additional 80000-byte callback row test
checks overlapping COPY in both directions across 64KiB. Existing
INDEX8 I/O-count, cross-bank, hardware and format tests retained.
Complete host suite 139 PASS messages; ASan/UBSan BitBlt test passed.
Native Open Watcom compile/link and speed not measured here.

## Native validation

Build as usual, keep optional tracing off, test Enhanced mode. Scroll
File Manager and Write/Notepad, drag windows, use Paintbrush copy/paste
and move selections in both directions, including a large canvas.
Inspect for corrupt edges, stripes, stale pixels, cursor damage and
normal shutdown. Report subjective changes without treating them as
controlled benchmark results. Retain the native log and linker map;
primary segment was 3118 bytes free before this change. v0128 fallback.
