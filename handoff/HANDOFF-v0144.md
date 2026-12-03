# Palettium — v0144 staged planar screen checkpoint

Read HANDOFF-v0143.md and VALIDATION.md in full; the former summarizes the
project mission, conventions, recent native evidence, backlogs, next
chipset goal and code-map risk. Retain HANDOFF-v0133.md for detailed
architecture and historic native testing. Read docs/v0144-planar-screen.md
for this latest change, plus the relevant v0136–v0143 notes.

## Latest checkpoint

v0144 adds isolated host-only Win16 planar PDEVICE/host admission,
exact 640x480 INDEX4 logical surface, fixed16 COLORREF/PCOLOR,
transactional GDI publication, token identity, Pixel/ScanLR.
Host tests cover 4096 ROP2 combinations and rollback, original native
INDEX8 validator unmodified and rejects new PDEVICE. No actual
PALWIN31 linkage beyond same-width marker. Latest native Windows
v0136 (640x480x256 default, opt-in 800x600x256, 1409 primary bytes
free, KERNEL-only); latest native DOS planar v0142 passed. v0143/v0144
are host-staged. No need to rebuild native for this patch.

## Immediate next step

v0145: integrate staged screen/DDB/mono target resolution and blit/mask
routing, using RG_Device and existing shared renderer. Verify raw
INDEX4 same-format transfers including huge selector boundaries,
explicit mono color/ROP semantics, correct target identity. Then
physical objects/brushes, text/cursor/DIB and native VDD lifecycle.
Do not change live INDEX8 or advertise a mode before prerequisites.
Keep user in Enhanced mode for actual native tests; check map
capacity and KERNEL-only imports with Watcom. If report looks stale,
ask user first about right file copied.

Eventually S3 Trio64 or another genuinely different chipset with
software baseline then optional accelerator per-operation overrides;
no VESA. Keep v0133 Paintbrush drag-vs-VGA performance backlog
(no dashed outline on either) and v0137 slow planar scalar-I/O.
Emulator functional/relative workload tests, not physical speedup
claims; bare metal measurements separate. Do not get stuck tuning one
mode indefinitely. See HANDOFF-v0143.md for full plan.
