# v0199 — independent resource inventory

Latest native driver remains v0198 (accelerated S3 Enhanced DOS return
failed; do not continue OEM S3 debugging); validated software controls
are v0195/v0196 S3Accel=0 and the accepted ET4000 baseline. v0199 changes
only resource research, tooling and host tests.

The user provided PALRES.TXT: exactly 80 entries. The resource metadata
reference is windows/win31/resources/reference-vga31.json; the contract
and unknowns are in docs/v0199-resource-contract.md. The resource audit
reads the maintainer's local file and prints only structural fields, never
donor pixels, palette values, proprietary strings or code. Run:

    python3 tools/audit-win31-resources.py ~/Downloads/vga.drv > PALRES2.TXT

Next use the returned structural information to generate new OEMBIN
payloads and original standard artwork, maintaining shared profile
geometry, all public IDs, masks and correct memory flags. Investigate
custom STRINGS type 1000/1010 separately. Do not assume all donor resource
IDs are publicly required or that the donor's aligned byte lengths are
logical sizes. Keep old donor binding as temporary test control. No
change yet to Windows runtime, hardware code, INI or installer. No
native test requested. S3 Enhanced acceleration remains deferred.

Validation: six synthetic audit unittest cases pass (DIB, cursor,
icon groups, OEMBIN, NE parser integration, reference comparison).
Full host test-all exit 0; see evidence/v0199-host-test-all.log.
Native Watcom/Windows validation not attempted and not needed yet.
