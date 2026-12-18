# v0273 — native retirement PASS and shared Win3.1 client transaction

Read docs/v0273-native-client-transaction.md first. Actual matched
v0272 report PASS: exact two faults/two retirements, DX:AX 12365A7B,
VMCB frame=actual callback 80666F70, high=83C00000, U/S set in
backing/frame PTEs. RF not set in native faults. Original report
in handoff/evidence/v0272-native-PALRET.TXT. No D0 repeat needed.
Remove isolated PALRET entry and temporary exclusion or restore
known-good snapshot/CONFIG.SYS; cold boot normal configuration.

v0273 moves checked client binding, snapshot, alias/closure and
once-only byte event/publication to reusable Win3.1 module.
PALRET uses it with same test-specific event; staged private
native page entry uses actual VGA-family guest model with exact
scope/lifetime and stable code witness. Host-only new paths;
production native physical-owner callback remains DIRECT-only.
No Tseng-specific OS rules, no new production upper-memory
dependency. Next implement qualified live owner byte/latch/
scratch transaction, then actual native router and scope proof.
No new native run for this incremental overlay.
