# v0231 — LE compatibility packaging experiment

Read docs/v0231-win31-compatibility-pack.md. v0230 native PALMARK
silent, Windows starts fine; installed PALMARK audit PASS and
actual SYSTEM.INI correctly references PALMARK. Three user
reference VxDs examined only for LE metadata, not code dependency.
Common differences include zero-based first object 2045h,
512-byte file page alignment, nonzero preload count and DDB
entry flags 03h in first object versus Watcom PALMARK layout.
MZ size also differs; VTDAPI has no real-mode entry.
No single cause established. Preserve original marker machine
code, rebuild only a narrow original LE wrapper to test these
format differences together. No OEM bytes used or redistributed.
One native boot of PALCOMP, intended to stop startup with old
PALMARK v0230 text; remove device line afterward. If positive,
narrow format requirements and generalize only verified facts.
If silent, continue loader diagnosis, not hardware or callback
workarounds. Existing VDD/display/grabber unchanged. No S3 OEM
acceleration work.

Build with sh windows/win31/vxd/build-compatprobe.sh or repack
existing build/vxd/PALMARK.386 with Python tool. Actual supplied
native PALMARK successfully repacked, static output audit passed;
no host Watcom or VMM runtime. Tests cover independent fixtures
and exact code identity, sole fixup, layout and refusal.

Full host test-all exit zero, 290 PASS lines. 13 existing LE checks
and 3 packer tests pass. Final focused run tightened table and
reserved-header validation. Actual 4587-byte PALMARK became a
728-byte PALCOMP with identical 120-byte marker code. Native runtime
validation pending.
