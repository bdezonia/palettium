# Palettium — v0154 common DDI storage aliases

Read docs/v0154-ddi-aliases.md, HANDOFF-v0151.md and HANDOFF-v0149.md.
User tested v0153 successfully. Supplied PALLOG.TXT confirms Enhanced
800x600x256, zero point/cursor failures, normal hook lifecycle and
shutdown. Actual v0153 map not supplied. Native v0153 is fallback.

Both staged and native BitBlt use common pal_ddi_alias_source after
successful shared target binding. Identical views normalize to one
device, conflicting overlapping views refuse, small disjoint spans
allowed. Planar physical pitch is compared rather than logical stride.
Huge selector ranges conservatively guarded as in staged adapter.
Unchanged native screen fast path, rendering kernels and cursor rules;
no native planar activation or new mode advertisement.

Native test: usual complete Watcom build, copy new PET4K31.DRV to
the VM from DOS, same SYSTEM.INI. Repeat Enhanced Paintbrush drawing,
selection/drag/place and clipboard transfers, native text and cursor,
large bitmap transfers and clean shutdown. Send new PALLOG.TXT and
PET4K31.map. Keep v0153 fallback. No routine Standard mode repeat.

Next: share resolved BitBlt operation dispatch, then Output and
text/cursor/DIB policy; keep one elegant format-neutral renderer.

Clean host test-all: 193 PASS messages; targeted ASan/UBSan suite
passed (leak detection disabled for host environment).
