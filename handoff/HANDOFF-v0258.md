# v0258 — prune and resident context adapter

Use docs/v0258-resident-context.md and docs/v0257-native-vdd-route.md.
The private client selector/interval protocol is retired; previous ZIPs
and history preserve it. Apply v0258 overlay over v0257 and run
python3 tools/prune_v0258.py before testing or committing. This is
necessary because an overlay cannot delete older source files.

The existing shared capture/restore algorithms are connected through
a resident owner backend, and the deferred focus path no longer depends
on a private PM handshake. Host model tests boot and switch VGA/ET4K
via the native-shaped resident bus. Production selected VDD integration,
actual scope authority, direct-access hidden-state policy, public
services and grabber remain open. Next build real selected VDD port
routing and lifecycle, not new private selector experiments.

Validation: complete host suite exit 0, 359 PASS lines (retired probe
and protocol tests intentionally removed). Native inventory 165 planned
jobs. Freestanding 32-bit C89 syntax checks with Watcom keyword and
limits.h stand-ins pass. Prune verified against exact v0257 bytes:
all 25 deleted, refuse modified file without any deletions, idempotent.
No actual Watcom build or 86Box execution.
