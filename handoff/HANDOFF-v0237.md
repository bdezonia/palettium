# v0237 — native Win386 private page allocation diagnostic

Incremental over v0236. PALMEM.386 connects the existing private
page provider to original documented Win3.1 _PageAllocate,
_PageGetSizeAddr, _PageFree shims. Runs once at Init_Complete, two
simultaneous fixed zero-initialized blocks 64/256 pages, independently
checks VMM size/address, full-byte zero and different pattern tests,
bounds and release. Read-only five-bank PALMEM.EXE report. No
hardware, traps beyond read-only INT2F, guest mappings or video grants.
Existing PALOBS observer unchanged; shared LE packer has explicit
memory profile with full native shim byte audit. No DLL/DRV change.

Read docs/v0237-native-page-probe.md for build and ONE Enhanced
mode test, MEM1.TXT, and rollback. Use PALMEM instead of PALOBS only
for this experiment; keep stock/OEM video entries. No new native
test on every chipset. Native test and actual Watcom build pending;
host tests/ASan/UBSan/32-bit layout and independent GAS encoding
validation only. No resumption of S3 OEM acceleration work.

Full host test-all exit 0, 310 PASS lines; evidence in handoff/evidence.
