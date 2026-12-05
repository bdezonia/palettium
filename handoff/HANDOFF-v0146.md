# Palettium — v0146 staged planar physical objects

Read HANDOFF-v0145.md, HANDOFF-v0144.md, HANDOFF-v0143.md, VALIDATION.md
and docs/v0146-planar-objects.md for constraints and evidence.

v0146 extends staged planar targets with fixed16 physical objects,
RGB-preserving mono dithering, owned color/mono bitmap brush tiles,
DRAWMODE prefix, object BitBlt, rectangle, scanline and polyline
routing. Existing shared renderer and native INDEX8 untouched
apart from marker. Actual native RealizeObject/FAR handling not
wired; private DDB and monochrome tile color wire contracts
remain candidates. Host-only, no Windows capability change.

Next v0147: staged text through actual target resolver, validated
font reads and geometry, physical/mono colors and opaque background.
Then cursor and DIB paths, native Win16 adapter, private layout
instrumentation and VGA mode/VDD lifecycle. Preserve native v0136
(1409 primary bytes free, KERNEL-only, Enhanced primary test),
no unsupported mode advertisements. No VESA. Second real chipset
S3 Trio64 candidate software baseline then acceleration. Retain
Paintbrush selected-pixel lag vs MS VGA and slow planar scalar I/O
backlog; neither driver maintains dashed outline; emulator timing
is not physical card throughput.
