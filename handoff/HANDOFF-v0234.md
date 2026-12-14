# v0234 — native shared-registry probe and multi-page LE

Read docs/v0234-native-registry-observer.md. PALQ32 is the untouched
native-proven control. New PALOBS.386 uses the same audited native
wrapper envelope and actual host-tested C89 observer/owner/registry.
New seven-bank v0234 report uses version and monotonic nonwrapping
epoch; DOS PALOBS.EXE accepts optional filename for comparing reports.
No video grants, video hooks, hardware access or production VDD changes.

Build sh windows/win31/vxd/build-observe.sh and
sh dos/build-vmm-observe.sh. The new separate compatibility packer
validates bounded resident code/data/const objects, internal absolute
and same-code relative fixups, source lists and cross-page pairs;
one combined resident LE object, all pages preload, sector-aligned
pages. Real GCC i386 ELF linked core/wrapper/const-table test
(24 absolute/26 PC-relative relocs) packed via a reconstructed
Watcom-shaped host fixture and matched independent relocation model.
Not actual Watcom or native. On pack rejection, preserve and request
PALOBRAW.386 plus build output; never install raw. Native test pending.

One Enhanced boot, only PALOBS device line, leave OEM VDD/grabber
and driver untouched. Separate prompts A/B, reports OBS1, OBS2,
then close A, report OBS3 from B; optional OBS4 after closing B
and opening new prompt. Current guest PASS alone not sufficient:
compare generations, live/stop/destroy counts. Do not force handle
reuse. Remove experimental line afterward. No S3 OEM acceleration
or VESA. Next actual backing/ownership only after qualification.

Full host test-all exit zero, 296 PASS lines; five new packer
tests and focused sanitizer run passed. Final focused tests also
cover successful epoch retry and refusal of unstable reports.
