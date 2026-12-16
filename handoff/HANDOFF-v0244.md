# v0244 — firmware-compatible independent DOS startup image

Continue v0243 first-system ownership bootstrap. User has confirmed
v0242 isolated DLL fix. No new Watcom run since that repair.

New host-stage C89 text seed derives only approved firmware
register/palette/normalized access, map-zero 256x16 glyph rows,
typed extension inventory, and measured BIOS video information
from the first authorized complete system capture. Pending until
successful initial restore and arm. Failed bootstrap discards it.
No desktop or boot console pixels, old latches, arbitrary fonts
or unused VRAM copied. Never capture a late Windows desktop.

Fresh guest exact generation, same live registry/map/binding,
matching observed raw BIOS video ranges, independent backing.
Generate eight blank pages in the already sampled aligned odd/even
layout, active font rows, zeros everywhere else; compare whole
backing after all writes. Defined target cursor locations/latches.
No publication/grant, hardware/BDA access or BIOS invocation.
Separate existing publication/readiness/mapping/dispatch. Invalid
or failed seed does not expose guest bytes. Model exercises IBM
VGA and 1MiB ET4K including actual capture/restore, isolation and
recycled handle, fault paths. See docs/v0244-initial-dos-text.md.

Important: the platform must obtain genuine compatible startup
BIOS state, qualify full text scanout mapping (native route probes
only sampled CPU byte routes) and establish actual exclusive
Win386 ownership. If no qualified mode-03 source, refuse this seed;
do not assume all boots are text 80x25. Do not fabricate IVT/ROM
or unrelated BIOS bytes. No VESA or S3 OEM work, no native runtime
or SYSTEM.INI change in this revision.

Next: work toward true VDD authority and actual native mapping
and scheduling services, starting with init-order and ownership
contract analysis. Accumulate native tests to meaningful milestones.

Validation: full host make test-all exit 0, 330 PASS entries
including expected-negative fixtures. Focused strict C89 and
ASan/UBSan pass (LeakSanitizer disabled). Native-list shows
138 planned jobs, adding both widths of vga_text_seed.c.
Evidence: v0244-host-focus.log and v0244-host-test-all.log.
No new native build or test is requested yet.
