# v0144 — staged Win16 planar screen admission

Native v0142 DOS verified, v0143 generic VGA RG_Hardware backend
staged. v0144 connects it to a separate Win16-private screen host
candidate using existing C89 color, ROP and screen geometry semantics.

## Private ABI and isolation

`pal_planar_screen.[ch]` is intentionally absent from PALWIN31 build
sources; no changes to existing native PDEVICE validator or INDEX8
screen host. A planar candidate has the same packed 20-byte
PAL_PDEVICE ABI (type 2000h, valid magic, reserved=0), dimensions
640x480, pitch=320 **logical packed** bytes/row and bpp=4 (not 1).
Plane organization 1 bit x 4 planes belongs to the GDIINFO candidate.
Physical aperture pitch 80 is not the logical stride. The old
`pal_pd_valid` refuses planar candidates; the new profile-only
validator refuses INDEX8. No additional planar geometries accepted.
Candidate GDIINFO uses v0138 format policy, without palette, huge
DDB or DIB capability flags; not a live capability claim.

## Transactional startup and drawing

Require explicit platform-owned hardware callback (later authorized
Win16 mode wrapper), nonzero GDI token, mandatory restore/shutdown,
atomic publish callback, inactive host and binding. Fixed palette
backend must not expose dynamic palette hook. Color model is immutable
observed reference table; hardware mode callback establishes palette.
Use rg_hw_open, then reject unexpected negotiated format, dimensions,
pitch, capacity, callbacks or pixel dispatch. No publication yet.
Construct ACTIVE image and call the platform publish callback. Its
responsibility is a complete validated copy into GDI storage or no
modification. Resolve no screen token until commit succeeds; failed
publish or mode mismatch closes hardware and leaves host inactive.
No native FAR access or Enable/VDD authorization inferred.

After commit, token lookup validates private PDEVICE, active binding,
exact logical device format/geometry and identity. Screen pointer is
borrowed until stop, not GDI FAR address. Expose staged screen
ColorInfo (fixed16 nibble PCOLOR), Pixel (shared all-ROP2), and ScanLR
(shared raw format-aware function) with token rejection. Read Pixel
ignores input color; writes require nibble PCOLOR. Stop invalidates
token before hardware restore; repeated stop harmless. No native
cursor, object, memory DDB, DIB or blit routing yet.

## Validation

Actual generic VGA backend over independent DOS register/plane
mock, active image publication, reentrant start refusal and rollback
on incomplete publish/wrong negotiated INDEX8. Missing shutdown
refused before I/O. All sixteen reference ColorInfo round trips;
4096 combinations of 16 ROP2 functions and 16x16 pixels compared
with per-bit oracle; directional ScanLR and stale/wrong tokens,
malformed PDEVICE and format/geometry refusal. Existing native
INDEX8 validator remains unchanged. No new native map growth,
except same-width build marker. Full host regression; no native
build or repeat required.

## Next

Integrate staged planar screen and planar DDB/mono target routing
with shared ROP3 blit and mask conversion. Then physical objects,
brushes, DRAWMODE, text/cursor/DIB paths and Win16-local platform
I/O/ownership; decide integration into existing host versus separate
cold adapter at map audit. Enable only after complete mandatory DDI
paths and correct VDD/grabber policy. Preserve native v0136 baseline,
performance backlog and second chipset objective.
