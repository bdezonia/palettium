# v0130: cached huge DDB selector windows

v0129 is functionally native-validated. Window movement improved, but
Paintbrush drag/placement at 75x75 is difficult and 300x300 unusable;
line-at-a-time text scrolling also slow. Latest session includes a
474x247x8 huge bitmap (65412-byte logical segment payload, 124-byte
padding). Counters are session totals, not per-operation timings.

## Change

Before this patch every huge byte callback translated its logical offset
using a quotient and remainder by segment payload size. Cache the
current logical segment start and selector in the private initialized
PAL_BitmapAddress context. Within that window only subtraction and a
range check are needed. A miss computes one quotient and updates the
window. Bounds checks precede cache access; logical offsets exclude
inter-selector padding. Unsigned subtraction detects backward jumps.
No global cache or persistent selector lifetime extension. Small DDB
callbacks unchanged. Shared graphics and hardware interfaces, external
DDI layouts, cursor exclusion and ROPs unchanged. Internal address
resolver now takes a mutable initialized context; the existing native
callbacks already supply one. Adds six bytes per prepared context on
Win16, not per pixel or persistent framebuffer. Diagnostics use the
same initializer. No new segmented code placement.

Example: sequential access to a 300x300 8-bit DDB with 218 complete
rows per segment needs one window transition, rather than a quotient
and remainder for each of 90000 bytes. This is an algorithmic count,
not a native benchmark. Smaller selections on a huge backing bitmap
can benefit too; small-to-small blits and screen banking are unchanged.

## Tests

3437852 address comparisons against independent quotient/remainder
oracle, on 474x247, 640x480, 1024x1024, 1024x1024 mono and 300x300
layouts, two selector increments, both sequential traversal directions,
arbitrary jumps, partial final segments and independent contexts.
Check window transition counts, invalid offsets/null outputs and
reinitialization to a small nonzero-offset bitmap. Existing native
wrapper simulations and full host suite passed (140 PASS messages).
Native Watcom compilation and native speed not measured here.

## Native test

Build as usual; keep optional trace off for speed comparison. Drag and
place a 75x75 and 300x300 selection, scroll line by line in Write or
Notepad, check copy/paste and cursor artifacts. Test a large bitmap
with a selection crossing selector boundaries; exit normally and send
map and log. If still slow, run separate short trace sessions with
OpTrace=1 (no per-call I/O), one without drag and one with drag, then
compare ROP, dimensions, source and destination signatures. Do not
infer which ROP dominates from session totals. A future generic
span-storage interface could reduce per-byte dispatch further; it is
not implemented here. v0129 remains fallback.
