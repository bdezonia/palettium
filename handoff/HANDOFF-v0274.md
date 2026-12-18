# v0274 — live physical owner decoded byte and exact witness

Read docs/v0274-live-owner-byte.md and v0273 native client transaction.
Actual v0272 isolated PALRET PASS remains the native qualification;
no repeat D0 test. v0274 stages live sequential A000 owner reads/
writes with exact lifetime, full V86 fence and audited resident bus,
physical VGA-family pipeline/latches, and exact scratch shadow.
No physical aperture preread for guest writes. Latch-dependent
witness writes use bounded temporary dump/replay (not whole VRAM).
Both read/write bank direction and actual register/hidden-phase
preservation checked in host model. All old backing groups can
be dirty; exact disjoint witness admits other pages without
directly exposing the witness. No capacity reduction or chipset
policy in Windows. Native page router remains DIRECT-only.

Next use v0273 client transaction for staged physical native byte
retirement with terminal failure handling, extend qualified live
packed/odd-even access separately and prove actual native scope
for router, PM aliases, scheduler and selected VDD init. No
native build or new native run here. No production upper-memory
dependency and no need to reinstall PALRET.
