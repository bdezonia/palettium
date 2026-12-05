# v0147 — DDI consolidation before expanding native depth

## Architectural decision

The user's requirement is a reusable, elegant framework, not four
different display drivers inside one repository. v0138–v0146 staged
planar work to protect a proven INDEX8 route. That isolation was useful
for testing independently, but **not** a permanent boundary for
BitBlt, Output, physical objects, text or cursor.

Differences that belong in policy or a storage backend:

- A display's logical RG_PixelFormat, GDI plane/depth advertisement,
  palette/physical-color interpretation and hardware mode/ownership.
- DDB storage: packed memory with selector spans, versus row-interleaved
  bitplanes mapped to packed logical INDEX4. Never confuse this with
  VGA aperture organization.
- Native FAR range checks, selector byte/block callbacks and cursor
  exclusion / VDD ownership at the Win16 platform boundary.

Differences that do NOT justify separate implementations: traversal,
ROP truth tables, pen/brush realization, monochrome conversion/dithering,
cached tile resolution, target identity, clipping and geometry.

## What is consolidated

The staged pal_planar_objects and pal_planar_target have been **renamed
and replaced** by pal_ddi_objects and pal_ddi_target. Remove the four
obsolete tracked files (see patch notes). Do not retain dead compatibility
copies or add another color-specific target adapter in subsequent work.

PAL_ObjectPolicy owns the display format, borrowed context, logical
foreground/background mapping and physical-to-mono lookup. Two small
initializers supply INDEX8 system palette and fixed16 models. Both
profiles use exactly one pen/brush realization and resolution path.
Dynamic logical palette tags remain legitimate only for INDEX8;
fixed16 accepts literal RGB and physical hatch background nibbles.

The identical PAL_DDISession target adapter accepts a live screen lookup,
token and policy. It has one binding, source/destination identification,
overlap handling, raw/mask/pattern BitBlt, Pixel/ScanLR, tile capture
and Output implementation. Mono and packed DDBs reuse existing
pal_bitmap and pal_bitmap_device; four-plane DDBs use their storage
provider. The two mutually exclusive storage contexts share a union.
Only storage admission knows the current DDB depth restrictions.
The screen host still owns its lifecycle and validates the exact token;
the drawing adapter does not control modes. No other DDB depths are
advertised or presumed valid.

The v0124 ordered RGB dither and tile resolution are no longer duplicated.
One implementation of each lives in pal_objects.c. The actual native
INDEX8 pal_win16_resolve_tile now only decodes physical DRAWMODE colors
and calls the shared tile mechanism; the native existing mono brush
path also calls the common dither. The staged adapter calls those same
functions. Native local copies are disposable on failure; cached object
images remain untouched. Keep raw/mono bitmap transfer semantics
separate from object intensity conversion.

## What is still transitional

The complete generic host adapter is **not linked into the native
driver yet**. The existing Win16 export wrapper still has its
native target marshalling, optimized far small/huge storage and block
callbacks, native diagnostics and cursor exclusion. Its object
initialization still uses common RG physical constructors through
legacy palette conveniences. Do not mistake passing a generic INDEX8
host fixture for actual native migration.

Next milestone must consolidate the actual existing adapter into the
common mechanisms, not add more planar-only functionality. Preserve
native block/fast-path dispatch, current timing-sensitive cursor
exclusion/read-through, pointer range checks, tracing behavior and
segment ownership. Use incremental native verification; do not
blindly link the generic host route into the nearly full primary
segment. Code-map risk remains (v0136 primary 64127/65536, 1409 free).
After native object/target consolidation, implement one format-aware
text/cursor/DIB path for both existing formats; only hardware and
color policy should vary. Keep second-chipset and bare-metal
measurement goals; no VESA.

## Validation

The real mode-12 host mock continues to run all v0145/v0146
integrated tests. The same generic adapter now also runs an INDEX8
reference screen with system palette and checked packed/mono memory,
all 256 ROP3 codes across all nine target pairs for raw, mono-pattern
and color-pattern cases (41472 independent per-bit comparisons),
512 comparisons to native pen/brush/mono object policy for literal
grays and translated palette colors, packed huge overlap and geometry.
Raw buffer comparisons cover actual small color/mono backing banks;
the previous test's per-case memcmp bank indices were corrected.
Existing native-shaped Win16 export tests exercise actual BitBlt,
Output, monochrome masks, patterned objects and DIB wrappers.

This patch **changes native source**, unlike v0145/v0146. Native
Watcom link/map and Enhanced runtime validation required before
further migration. Keep v0136 native fallback and use a disposable VM.
Build as normal, inspect map/import audit; smoke test Paintbrush
red/white spray, patterned brush/control glyphs, text, selection and
clean shutdown. Return fresh PALBOOT.TXT and PALWIN31.map. Ask
about the newly copied driver first if marker is stale.
