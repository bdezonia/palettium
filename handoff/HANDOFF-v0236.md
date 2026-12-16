# v0236 — private VM backing store and Win386 page-provider seam

User OBS5.TXT is native v0235 PASS (preserved as
handoff/evidence/v0235-native-OBS5.TXT). Three old refusals were exactly
two early attached-stage VM_Resume and one terminating-stage VM_Suspend.
No misses, actual refusals, hardware accesses or video grants. Two
guests initialized, one destroyed, one surviving, generation 3.

Read docs/v0236-vm-backing-storage.md. New C89 storage allocator
contract; real per-VM image including independent plane storage,
registry association, publication guard, embedded guest dispatch
binding, detach-before-release and retryable quarantine.
Win386 flat page provider uses injected fixed system memory services,
distinct allocation handle and address, exact capacity and bounded
transfer, NO native VMM bridge or hardware calls. No change to current
native observer or existing display driver. No new native test this
revision. Next: isolated VMM page-allocation/free bridge and native
allocation diagnostic, then initial snapshot policy. Do not return
to S3 OEM VDD acceleration experiments. No VESA.

Focused host tests and full suite evidence in handoff/evidence.

Full host test-all exit 0, 304 PASS lines. Focused tests also pass
ASan/UBSan with LeakSanitizer disabled (ptrace environment); explicit
allocation retirement and handle reuse verified. Native v0235 PASS
is the last native result, not a claim of native page allocation.
