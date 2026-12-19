# v0290 — restored owner-map provenance

Read docs/v0290-owner-map-publication.md. User verified v0289
new symbol and fresh installation. Native repeat 75:00 and
BOOTLOG(7).TXT identical to (5),(6): display initialization
stops before INITDONE=Display. Do not assume stale binary.
v0289 layout trace was unavailable, suggesting missing or invalid
shadow, not proven bad VGA layout.

Fix swallowed pal_vga_owner_map_seed failure in context restore.
Required map seed part of fenced restore, failure prevents owner
publication. Positive arm and range projection check pure shared
epoch readiness independently of config stability. Native traces
4C seed codes, 4D arm epoch code, 7E:page with green epoch status,
E0..FF valid-shadow layout details. See docs. Both selected board
injected seed and post-bootstrap no-shadow tests pass; all existing
suite and packer tests pass. Native specific failure is not yet
proved. Same traced PALVDBG.386 name and recovered SYSTEM.INI,
same build/pack and boot commands. Resume v0291 on user's trace.
