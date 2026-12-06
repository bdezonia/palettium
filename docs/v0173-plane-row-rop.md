# v0171–v0173 — direct bit-plane ROPs and wide brush/cursor speed

## v0171: native plane rows as a storage capability

Optional paired RG_Device read_plane/write_plane callbacks expose one
MSB-first row of physical bits, plane 0 = low color bit. Both VGA mode
12 and planar DDB memory implement this interface; logical packed rows,
masked logical byte writes and scalar fallbacks still exist. No hardware
or Windows-specific rendering code is in the shared ROP kernel.

The shared kernel works a bounded 128-byte chunk at a time. Shifted
source spans need at most one extra byte; clipped edge masks preserve
neighbors and odd-width padding. Same-device overlaps traverse in
memmove order. Mono expansion is a per-plane bit mask; color reduction
ANDs plane matches against the physical background. ROP3 uses the same
truth tables as every other format. COPY skips interior dest reads.
Explicit RGB translation, custom pixel hooks and ordinary packed
surfaces retain their existing paths. No shadow framebuffer or VESA.

## v0172: cursor rows in the same storage representation

Apply the cursor AND/XOR masks to physical bit planes, preserving the
raw saved-under color contract for ScanLR and persistent scratch for
foreign-stack Win16 timer callbacks. Skip unchanged planes, group
changed restore rows, and preserve transparent neighbors drawn while
the cursor is shown. Existing grouped packed and scalar compositors
remain available. In the independent VGA mock an aligned 32x32 white
cursor over color 6 changes only two of four planes: show/hide writes
512 total rather than 1024; no hide aperture reads for full-byte masks.
This is traffic evidence, not a native speed measurement.

## v0173: shared brush span ROP

Use the same plane-row ROP kernel for solid non-copy and owned pattern
scanlines (including dither), mapping ROP2 to source-independent ROP3.
Existing solid COPY hardware fills are retained; hatches keep their
transparent fallback. Common binary byte ROPs avoid wide arithmetic.
No separate planar Output engine.

## Native retest

Apply cumulative v0173 over v0170. Keep PET4K31.DRV and the same
Experimental16 profile, OP TRACE OFF. Compare thin and thick wide
brush strokes, dithered/patterned colors, moving selections in both
directions, scrolling and cursor transparency. Quick INDEX8 smoke.
Only observations and PALLOG if useful; no routine map. If performance
remains poor, collect targeted workload counters/timing and evaluate
VGA latch-assisted aligned copies rather than speculative state caches.
