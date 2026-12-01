# v0116 — Full-width shared cursor compositing

## Baseline

User reports v0115 Enhanced smoke test looks good. PALBOOT(20261201-234840).TXT records successful bitmap pattern realization and E2 mask composition, zero cursor rejections or mask mismatches, balanced repaint disable/enable counts, and BIOS restoration. Existing empty-count text failure 0004, spray-can defect, and flood-fill performance remain deferred.

## Changes

- `rg_cursor_show` accepts any initialized supported raw pixel format with a pixel drawing operation, within the existing signed 16-bit coordinate contract. Both show and hide use the device's selected `pixel_ops->mask` rather than calculating `(1UL << bits) - 1UL`, which would be undefined for 32 bits on Win16.
- The existing full-width saved-under array, two-pass save/draw, mask-aware overlap guard, hardware pixel override, identical-shape fast path, clipping, transparent-pixel and unchanged-value write elimination are unchanged. No private cursor object layout or Win16 DDI changes. The OS adapter still owns serialization and exclusion of the cursor from drawing; hide before reinitializing a visible cursor's device.
- Raw AND/XOR semantics are unchanged: `(old & (AND ? mask : 0)) ^ (XOR ? mask : 0)`. All storage bits participate, including RGB555/XRGB unused bits and ARGB alpha. All-ones is a physical pixel, not a guarantee of palette-aware white; this is not alpha blending or a new color-cursor format. Win16 adapter remains INDEX8 screen and its existing monochrome mask decoding.

## Validation

`make -f makefiles/Makefile.cursor test` and `make -f makefiles/Makefile.win31cursor test` pass. New independent per-bit byte-layout oracle checks 200 position cases (ten formats, flat/callback memory, two shapes including 32x32, five positions), 40 overlapping moves and 40 visible shape replacements. Compare whole buffers including unused packed bits, padding and trailing bytes, verify saved-under restoration and per-pixel intersection coverage. Callback layout exercises offsets beyond and around 64 KiB. Verify drawing override counts, identical-shape no-op, invalid destination rejection, offscreen/fully transparent no I/O (20 fully transparent cases). Existing native-shaped mailbox and compositor tests pass. AddressSanitizer/UndefinedBehaviorSanitizer cursor test also passes.

Clean project-wide `make -f makefiles/Makefile clean` and `make -f makefiles/Makefile test-all` pass (111 PASS messages). Host compiler is not Watcom; native build and runtime remain pending. No performance claim.

## Next

Enhanced smoke test: move cursor across colored drawing and window edges, open and close Paintbrush, check restored background and clean shutdown. No BMP unless wrong. Next introduce cross-format color conversion separated from raw storage. Keep spray-can and performance investigations deferred.
