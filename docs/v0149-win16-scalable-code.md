# v0149 — scalable Win16 code segments

## Why change now?

v0147's real native map has 64,539 bytes in the primary code segment
(997 free), with only 9,093 bytes in secondary code. The previous
compact-model relocation patches made room temporarily but required
hand-written far gateways from task-side diagnostics and lifecycle
functions. The user explicitly requested a structural fix now, not
another emergency relocation when the next feature overflows.

## Native build model

Use Open Watcom's large model (-ml) rather than compact (-mc) for
**every** C object in the Win16 display-driver build. Both models use
far data pointers, but large additionally uses far code pointers and
module-named code segments. Compile the whole DLL from source with one
model; do not mix old objects or near and far function-pointer tables.
The driver entry translation unit asserts 4-byte default code and data
pointers in the native configuration.

WLINK packs logical module segments with OPTION PACKCODE=48k. This
allows it to allocate additional physical code segments as the
program grows; normal packs target a 16 KiB margin from the 64 KiB
physical limit. OPTION FARCALLS keeps the linker's far-call optimization
enabled. This is not a guarantee of unchanged per-pixel call costs:
indirect and cross-segment calls may be more expensive. Preserve the
existing block/row fast paths and measure native responsiveness.

Eliminate the old compact-model workaround: PALDIAG_TEXT, PALINIT_TEXT,
manual placement pragmas, private pal_segments.h, and forwarding
gateways in palddi.c. Ordinary calls go directly to existing routines.
Keep actual semantic helpers and the same DDI FAR PASCAL exports;
the assembly interrupt hook and its explicit far C bridge are unchanged.
All code/data segments remain fixed, preloaded and non-discardable
(including staging builds). Existing KERNEL-only import, export, module
identity and residency audits remain mandatory; -s still prevents the
early USER dependency. No new color-depth or mode advertisement.

No shared renderer, hardware backend, object layout or DOS build changes
are necessary. Internal function-pointer structures may grow on Win16,
so all native C objects must be rebuilt together. The published
PDEVICE, logical/physical pen and brush, bitmap and font wire layouts
are unchanged. The separate data/DGROUP limit and the maximum size of
a single C module still exist; this is not unlimited memory.

## Guardrail, not an emergency patch

The build checks each physical code segment in the WLINK map and every
code segment in the actual NE binary. At least 8192 bytes must remain
below 64 KiB, including alignment and NE allocation size. A missing
large-model renderer or adapter segment, malformed/overlapping map,
incorrect assembly hook, insufficient reserve, invalid residency or
unexpected imports fails the build. The post-resource-binding script
also audits the final NE code reserve. Historical compact-model maps
can still be read with the old audit flags.

When one source module becomes large, split it by functional
responsibility; do not add manual far gateways to unrelated code or
split by color depth. Growth across smaller modules should be absorbed
automatically by the linker. The 8 KiB policy intentionally gives
advance warning rather than building right up to the limit.

## Verification

Clean host test-all: 184 PASS messages. The suite exercises the actual
native-shaped DDI wrappers and unified
activation/shutdown paths and synthetic positive/negative map and NE
budget fixtures. It cannot execute the segmented Watcom machine code.
The new code model needs an actual native link/map, KERNEL-only import
audit and an Enhanced-mode VM smoke test. Note real code segment
sizes, DGROUP, and whether common drawing or cursor speed changes.
Check startup, Paintbrush drawing, text, lasso, cursor, Calculator/
Clock controls, DOS foreground return and normal shutdown. Preserve
the v0147 validated fallback; v0148 never received a native test here.
Test v0149 (includes v0148) rather than building a near-full compact
v0148 just to observe a predicted overflow.

References:
- Open Watcom 2.0 C/C++ User's Guide, 16-bit code/data models and
  module code segment naming:
  https://open-watcom.github.io/open-watcom-v2-wikidocs/cguide.html
- Open Watcom 2.0 Linker Guide, PACKCODE and FARCALLS:
  https://open-watcom.github.io/open-watcom-v2-wikidocs/lguide.html
