# New phase: resource, VDD/grabber and installation independence

## Stop point

User explicitly reports v0198 still fails native accelerated DOS
switching and agrees to stop the OEM-specific acceleration repair
cycle. No v0198 native log supplied, so exact failure stage unknown.
Do not infer more than the report. User does not want a collection
of special cases just for S3. Latest source v0198 is retained for
history and host-validated architecture, not a native stable claim.

Known runtime status:
- ET4000AX: v0173 accepted (16/256 color paths, native Win3.1 Enhanced).
- S3 Trio64 4MiB mode 69h: v0176 native DOS baseline, v0179 DOS engine
  native tested, v0185 Standard Win3.1 engine native tested.
- S3 Enhanced software: v0195 five clean DOS round trips, v0196
  S3Accel=0 four clean trips; safe runtime control.
- v0196 S3Accel=1: initialization and physical smoke pass, 75936 fills,
  7 blits, no engine faults; DOS return corrupted. v0197 confirmed
  MISC EF->04, CRTC FF, mapping invalid, no successful replay.
- v0198 callback-local preparation and recovery host-tested (236 PASS,
  17 lifecycle cases, ASan/UBSan), native still failed. Do not
  continue pursuing this with OEM VDD. Keep experimental code from
  becoming a permanent architectural requirement; when replacing
  the VDD, remove obsoleted compatibility code after baseline tests.
- Paintbrush dragging subjective improvement with engine, still slow.
  Windowed DIR scrolling slow vs fullscreen DOS. No bare-metal
  performance claims from emulation. Retain as backlog.

For immediate use: restore the last tested software driver (v0195
or v0196 with S3Accel=0). v0198 with accel off is host-tested, not
explicitly reported native tested. Keep known working INI and backups.
No requirement to perform another native test before new chat.

## Resources: first priority

Current complete build: tools/build-palwin31-complete.sh requires
a local VGA.DRV, compiles the chosen driver, invokes
tools/win31_trial_resources.py to extract donor NE resources into
tests/exes/PALBOOT.res, binds them with wrc, verifies exact resource
identities/flags/payload against donor, then checks imports/residency.
The extraction helper requires OEMBIN/FONTS, but this is not proof
that it is the only required resource. Audit each resource's meaning,
format, consumers and startup dependencies. Determine original
resource content and generation strategy, including fonts and any
system graphics. No donor resource bytes or OEM driver binaries in
the distributed source package. The user has local Windows media
for comparison; ask only for specific artifacts if needed.
Make fresh original assets; distinguish ABI-required IDs/layouts
from copyrighted artwork/font designs. Preserve donor build as a
temporary test control until donor-free replacement is validated.

Relevant files:
- tools/win31_trial_resources.py
- tools/build-palwin31-complete.sh
- windows/win31/{build-palddi.sh,build-palwin31.sh,README.md}
- docs/v0085-unified-win31.md, docs/v0075-enhanced-mode.md
- tools/check_win31_imports.py, tools/check_win31_resident.py

## VDD/grabber: investigate independently

The current ET4000 route and S3 route depend on existing OEM
components; exact S3 pair VDDS3764.386/S3911GRB.3GR. The OEM S3
private protocol was needed for Enhanced startup; the existing
RAM backing avoids some corruptions but is not a replacement
for virtualizing VGA/SVGA hardware. Read docs/v0190-s3-oem-contract.md,
v0191-s3-vdd-bridge.md, v0192-s3-restore-capture.md and recent notes.
Start from public Microsoft DDK documentation and freely licensed
references. Establish what .386 VDD, .3GR Enhanced grabber, and
.2GR/GR2 Standard grabber need to do and which are safe to reuse
from the user's existing Windows installation vs which require
a new component. Explore a generic banked device ownership interface
with small chipset callbacks, not parallel copies of all VDD logic.
Evaluate feasibility and licensing before building a distributable
companion. Validate independent phases: desktop, text/fullscreen DOS,
windowed DOS, Alt+Enter, repeated restores, startup/shutdown,
register state and content verification. No VESA. Keep OEM-compatible
baseline for comparison and rollback. A solo .DRV alone may not
cover all DOS support; do not promise otherwise.

## Installation and phases

Build target names PET4K31.DRV and PS3T6431.DRV; WfW naming
PET4K311 per user. 8.3 filenames, PALLOG.TXT. Desired target is
a simple donor-free command with selected hardware/OS, e.g. build
script target argument rather than a copied VGA.DRV path, and
documented/installable package that can set necessary OS configuration
safely. Audit runtime gates and settings; remove experimental magic
keys only after correct detection and supported modes are established.
Do not change several runtime components simultaneously.

Suggested sequence: resource audit -> original resource generation
and donor-free build -> native regression -> VDD/grabber architecture
study and implementation milestones -> simpler installer/config.
User welcomes batching code changes between native tests, but isolate
independent risky changes. Focus first on independence to avoid
further S3 OEM-specific hacks. Future Win95/98 adapters important.

## Handoff and versioning

This full snapshot includes source v0198, host logs, native evidence,
historical patches' checksums and refreshed docs. Historical checksum
files verify their original releases, not current versions. Latest
package manifest verifies the current full snapshot. No native
code change since v0198. Next actual code iteration v0199.
Read HISTORY-v0198.txt for detailed milestone history; individual
handoffs and docs available as needed rather than reading every one
up front. The user owns local Git and Open Watcom environment.
