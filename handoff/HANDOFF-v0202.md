# v0202 — independent VxD loader smoke milestone

Read docs/v0202-vxd-probe.md. Maintain original resources default and
v0200 native DRV marker. Donor-private STRINGS 1000/1010 are not needed
(initialization and unsupported adapter messages); permanently omitted.
New isolated PALPROBE.386 build using WASM/WCC386/WLINK, pure C89 control
policy and LE DDB/fixup audit. No hardware, services, device ID or VDD
replacement. Does not link into the DRV. Native Watcom tools unavailable
in development shell. Host test-all + synthetic LE tests; actual native
build and boot pending. Build and test on one known-good Enhanced VM
using WIN /B, retain VDD/3GR/settings; send new BOOTLOG.TXT/build output.
Restore SYSTEM.INI afterward. No Standard test or DRV rebuild needed.
Next: public VMM service/read-only diagnostics after loader acceptance,
then portable video-context model and independent VDD/3GR ABI work.
No S3 OEM acceleration debug; S3Accel=0 remains safe default.

Host evidence: handoff/evidence/v0202-host-test-all.log, exit 0,
237 PASS reports plus five new unittest cases (malformed subcases
and stub build cleanup included). Native build attempt correctly
reported missing wasm and produced no candidate.
