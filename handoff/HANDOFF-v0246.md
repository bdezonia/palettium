# v0246 — native isolated V86 page mapping candidate

v0245 actual native PASS: A generation 1 reads 0->4; B generation
2 reads 0->4; A reads 4->8; 12/12 expected bytes, no unexpected
callbacks. All three verbatim reports preserved in handoff/evidence.
No more PALPORT testing needed.

New PALMAP.386 reserves one page with _Allocate_Global_V86_Data_Area
(408h flags) during Device_Init, never maps until Sys_VM_Init.
Explicit system and per-guest NUL mapping; PG_SYS fixed page per
guest; verify MapIntoV86 against fresh high-linear PTE copy and
actual DOS data. VM_Not_Executeable verifies NUL frame before
Destroy_VM frees backing. Fail closed and quarantine on ambiguous
mapping or failed release. Read-only multiplex and PALMAP.EXE,
no user-provided address or map/revoke command. No actual device
assignment, hardware mapping, video ports/memory or OEM changes.

Build sh windows/win31/vxd/build-mapprobe.sh and
sh dos/build-vmm-mapprobe.sh. Single Enhanced disposable 86Box boot
with sole experimental device=PALMAP.386, existing VDD/DRV/grabber.
Two guests, A/B, PALMAP C:\MAPA.TXT and PALMAP C:\MAPB.TXT.
Close A normally; B PALMAP C:\MAPB2.TXT. Expect PASS all, same
segment, distinct generations, 4096/4096, B2 revoked=1 freed=1.
If native pack fails preserve PALMPRAW.386; no raw installation.
Actual Watcom and native service proof pending. See detailed
docs/v0246-native-map-boundary.md for architecture, limits, sources
and test instructions. Next actual VDD resource ownership,
scheduler and producer fences (not OEM S3 or VESA).

Host: full make test-all exit 0 (338 PASS lines, including mock
reader PASS and negative tests). Final shutdown guard also passed
focused C89 and ASan/UBSan rerun; 32-bit native layout assertions
and independently assembled shim encoding audit passed. 144 planned
native jobs; actual Watcom invocations and VMM execution pending.
