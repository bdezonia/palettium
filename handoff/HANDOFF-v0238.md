# v0238 — native page backing PASS; VM lifetime integration

User PALMEM.TXT is actual v0237 PASS, preserved verbatim in
handoff/evidence/v0237-native-PALMEM.TXT: 5 coherent banks, checks F,
64+256 pages, 1310720 bytes, 2 acquired/freed, 0 pending/error.
No more page-only test needed.

New Win386 pre-ownership page-backed VM controller composes shared
C89 storage, registry and page provider. Caller-sized stable record
pool, real invalid image storage. System at Init_Complete, guests at
Create_VM; lifecycle stage separate from video readiness. Stop on
Not_Executable; detach and free exact generation on Destroy_VM;
pending lease quarantined independently of handle reuse. Noncritical
exit cleans guests then system; critical exit never invokes memory
services. Refuses published/bound context, no hardware grants/maps.
Storage publish split from resident lifetime; native probe links
no publication or hardware replay. PALOBS/PALMEM profiles retained.

PALBACK native diagnostic (three 256KiB records only) verifies VMM
size/address and generation tags before/after create and destroy.
One Enhanced boot, two independent DOS prompts A/B, close A and
query from B into BACK1.TXT. Build/install/rollback and interpretation
in docs/v0238-native-vm-backing.md. No additional cross-chipset or
Standard test. Native shutdown release not observable in live
report; host-tested. Actual Watcom build/native v0238 pending.
Do not use real video capture or restart S3 OEM VDD acceleration.

Full host test-all exit 0, 319 PASS entries; focused C89 and
ASan/UBSan passed. LSan unavailable under ptrace. Freestanding
32-bit layout check confirms 3544-byte diagnostic state; native
Watcom/WASM build still pending. Logs in handoff/evidence.
