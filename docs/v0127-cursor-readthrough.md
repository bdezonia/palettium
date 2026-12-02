# v0127: ScanLR read-through of a software cursor

## Evidence and objective

Native v0126 log is clean with optional diagnostics off, 2218 ScanLR
calls and no failures, no text failure warnings, zero cursor rejects and
mask mismatches, clean BIOS restore. Primary code 61478 bytes, 4058 free.
The session counted 599 overlap hides, 50 scan batches and 351 deferrals;
these are not flood-fill-specific or elapsed-time measurements. Visual
flicker and speed were not reported. See handoff/evidence/v0126-*.

## Design

ScanLR is a read-only operation. Previously its screen wrapper hid the
cursor if any covered pixel intersected the entire reachable search row,
even when the search stopped before that pixel. Cursor composition could
then restore it on exit. This creates unnecessary framebuffer writes.

The shared `rg_gdi_scanlr_cursor` reads raw saved-under pixels at covered
(nontransparent) positions of a visible cursor on the same device.
AND=1/XOR=0 positions still read the real raster; they have no valid
saved-under value. All other pixels use the existing format accessor.
Cursor geometry is checked in long coordinates, then clipped to the
surface. No scan-induced pixel write, cursor hide, or state change.
Original scan fast path remains for null/hidden/foreign cursors,
unaffected rows and memory DDBs. A scan on an intersecting row incurs
additional mask/bounds checks; overall performance benefit depends on
saved-under work avoided, and is not yet measured natively.

The Win16 wrapper retains its existing draw hold through the scan and
ordinary end-draw release. Caller must serialize access to cursor state
and framebuffer; the shared helper is OS- and format-independent. Normal
cursor movement at end-draw is still allowed. No changes to interrupt
code, shape composition, draw batching, raster writes, object layouts,
Win16 calling conventions or hardware backend. Writes and blits continue
to exclude the cursor exactly as before.

## Tests

Full host suite exit 0, 137 PASS messages. 322560 primary read-through
searches (plus equally many foreign-cursor checks) using real composed
cursors on both flat and callback surfaces for all ten formats. Test
oracle uses original raster and input masks independently; all styles,
all starts, clipped/offscreen and extreme coordinates, all four mask
combinations, exact callback counts, no writes and unchanged composed
raster; cursor hide restores the original bytes including padding.
Actual Win16-shaped exports test search beneath opaque cursor, no false
match on cursor color, all directions/predicates, invalid style, no
cursor writes, unchanged visible cursor. Existing cursor guard, spray
mask, huge DDB and text tests PASS. Host simulation cannot verify
Watcom memory layout or IRQ behavior.

## Native test

Apply over v0126. Keep all optional trace switches off; keep established
cursor timer, mailbox and batching settings. Enhanced mode only. On a
large Paintbrush canvas, fill the whole area with a contrasting color
several times, leaving the mouse stationary while filling. Check that
fills do not stop at or draw around the cursor; move it afterward to
check underlying pixels. Try flood fill with mouse movement, ordinary
brush, text, spray. Exit normally. Save map and boot log and report
subjective speed and cursor blinking compared to v0126. Drawing may
still hide the cursor: this patch removes only the read-only search's
hide/show path. No timing/flicker claims until native comparison.
