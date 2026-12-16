# v0243 — first system VM bootstrap (host model)

v0242 isolated PALPROBE.DLL build repair confirmed working by user.
v0241 native master 133/134 plus successful separate DLL repair;
do not claim a fresh combined native run.

New map bootstrap refuses all but first unpublished sole creating
system VM, requires explicit pure authority check before any fence,
then captures an independent initial image, marks runnable, performs
ordinary restore, and arms trapped routes. No physical or guest
permission through the map while busy or faulted. Normal exact
capture/restore unchanged.

VGA/ET4K initial capture preserves supported committed registers,
palette and all VRAM, intentionally normalizes hidden state at an
explicit exclusive startup boundary, double-reads VRAM to verify
the new backing before any restore writes and chooses target
latches from the actual verified scratch row. No memory write
during initial capture. No mode setting, VESA, OEM VDD sharing
or S3-specific workaround. Model tests check both IBM VGA and
ET4000AX, authority/mapping/owner faults and backing read/write
and silent alias failures. See docs/v0243-system-bootstrap.md.

Next: clean DOS guest initialization policy and actual independent
VDD authority, including documented init and scheduler ordering
and fence/arm implementation. Do not claim host hooks acquire
Windows hardware authority; no hardware capture behind OEM VDD.
No Windows configuration changes or native test requested now.

Validation: full root make test-all exits 0, 329 PASS entries
(including expected-negative fixture diagnostics). Focused strict
C89 VGA and map tests pass with ASan/UBSan (LeakSanitizer disabled
because this executor does not support its ptrace operation).
Native-list shows 136 planned jobs, including both new Watcom
compile-only widths; real Watcom execution is deferred.
See evidence/v0243-host-focus.log and v0243-host-test-all.log.
