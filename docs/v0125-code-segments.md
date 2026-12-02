# v0125: Win16-local code placement

## Motivation and portability

Native v0124 has 1,134 bytes left in the primary 64 KiB code segment.
Do not change the global compact memory model, public DDI exports, shared
renderer interfaces, hardware callbacks, or interrupt entry points.
Win3.1 and WfW 3.11 can share this adapter layout. Windows 95/98 retain
legacy display-driver interfaces but require their own OS integration;
flat builds have no need for these Win16-specific placements.

`pal_segments.h` is private to the Win16 adapter. Its far qualifier and
placement guards are inactive in host/flat builds. Move additional
ordinary task-side trace routines to the existing resident PALDIAG_TEXT:
repaint/hook reporting, mask/control sampling, draw signature recording,
point tracing, bitmap region reporting and object target diagnostics.
Explicit far gateways in _TEXT preserve near calls to shared functions
and compact-model runtime arithmetic (particularly 32-bit multiply and
divide). No renderer, DDI signature, brush, bitmap layout or cursor
algorithm change. Diagnostics still obey the original trace gates;
far calls do carry a cost, especially with optional detailed traces on.
This is an incremental segmentation step, not a wholesale code-model
migration. Larger functional partitions can follow when necessary.

The build now audits the map's physical code-segment extents, requires
diagnostic/hook placement when applicable, and warns below 4 KiB free.
Existing binary import, export and residency audits still run. The map
check is not proof of correct generated calling conventions. Host tests
cannot execute segmented machine code. Native compile, actual headroom,
performance and runtime are unverified until the maintainer runs them.

Reference: Open Watcom C/C++ User's Guide, CODE_SEG pragma and 16-bit
memory models, https://open-watcom.github.io/open-watcom-v2-wikidocs/cguide.html

## Native check

Build normally over v0124. Save PALWIN31.map. In Enhanced mode, check
Paintbrush spray, ordinary drawing, fill, cursor and clean exit with
OpTrace=1 and PixelTrace=1. For this diagnostic-placement validation also
set MaskTrace=1 and ControlTrace=1; exercise radio/check controls and
small spray mask creation. Restore these optional trace keys to 0 after
successful validation. Preserve v0124 driver for recovery. No routine
Standard-mode repeat. Compare headroom and KERNEL-only imports.
