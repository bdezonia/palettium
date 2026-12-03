# v0142 — explicit VGA planar fixed16 palette

## Goal and scope

v0141 replayed Microsoft VGA.DRV public bitmap bytes and derived a
fixed 16-color raw-index table. BIOS VGA mode 12h has different default
color mapping; it is not interchangeable with the Windows reference.
Move the table into `common/rg_fixed16.c` as a shared semantic profile,
with the existing Win16 accessor delegating to it. No duplicate
DOS/Windows table and no hardware dependencies in the semantic profile.

`hardware/vga_planar/vga_palette.[ch]` is a platform-independent
VGA 6-bit DAC / attribute palette programmer, accepting a 16-entry
RGB table and caller-supplied serialized port callbacks. Not Tseng-only,
not a mode detector, not a Windows ownership/permission mechanism.
Call only after verified standard planar graphics mode, with exclusive
ownership and a mode restore path. No raw ports or selector accesses
inside common rendering code. DAC precision assumes a standard 6-bit
VGA DAC mode established by BIOS; no hidden RAMDAC command accesses.

## Register contract

Historical references: FreeVGA VGA register access and attribute
controller sections
https://www.scs.stanford.edu/20wi-cs140/pintos/specs/freevga/vga/vgareg.htm
and
https://www.scs.stanford.edu/20wi-cs140/pintos/specs/freevga/vga/attrreg.htm
and IBM VGA/XGA 1992 reference (see v0137).

1. Determine status port from Misc Output 3CCh bit 0 (3DAh/3BAh).
   Every AC read/write resets the index/data flip-flop at the status
   port before writing 3C0h. Palette access uses PAS=0; read at 3C1h.
2. Require AC10 graphics bit 0 set and 8-bit pixel mode bit 6 clear.
   Clear AC10 P54S bit 7, preserving other mode bits. Enable all four
   color planes through AC12 bits 0..3, preserve other bits. AC14=0
   removes the high DAC address bits; AC00..0F are identity mapping.
3. DAC mask FFh, DAC write index 0, 48 RGB components via 3C9h.
   Each component is eight-bit logical value truncated to six bits
   (0,128,192,255 -> 0,32,48,63). Index i now selects DAC entry i.
   Entries 16..255 not changed. Select DAC index with 3C8h before
   mask access (avoid consecutive 3C6h accesses that may expose a
   hidden RAMDAC command register).
4. Restore PAS=1 using status/index sequence even on preflight
   refusal. Snapshot AC10,12,14,16 palette entries, all 48 DAC
   components via 3C7h/3C9h and mask. Verify exact relevant bits,
   identity mapping and RGB components. On mismatch return failure;
   caller owns mode restore. Recheck after chart and BIOS reads.

This establishes register/scanout mapping, not actual analog signal
measurement. The canonical logical RGB values from v0141 remain exact;
actual VGA intensity is quantized. Do not assume physical hardware
throughput from emulator speed.

## DOS validation

Build `sh dos/build-planar.sh` from repo root with Open Watcom.
Copy `build/dos/PALPLAN.EXE` to a writable directory in the reference
86Box DOS VM. Run outside Windows from mode 03h:

    PALPLAN 512 PALETTE

Adjust 512 only if actual configured VRAM differs. The old
`PALPLAN 512` full-memory probe is still available and uses BIOS
defaults as before; not required for this patch.

New optional PALETTE path verifies the same mode and layout registers
as v0137, binds the existing planar INDEX4 storage, programs and reads
back the explicit palette, then draws a centered 256x192 region with
sixteen 64x48 swatches and white borders. Top-left raw index 0,
then row-major indices 1 through 15. Dark gray index 7 is on second
row, last column; light gray 8 is third row, first column.
It avoids the prior exhaustive logical and physical readback and
full-screen chart. Check the 16 tile centers with BIOS AH=0Dh (raw
indices, not RGB), verify palette mapping did not change, wait for
Q/q only. Take a screenshot using 86Box while the chart is displayed.
After Q, return PALPLAN.TXT from the working directory and screenshot.
On any failure log the result, restore BIOS 03h and send the file
even if there was no chart. Marker PALETTIUM PALPLAN BUILD v0142.

Host DOS mock covers both original full and new compact path,
independent AC flip-flop and DAC register model, active color/mono
status port, expected six-bit components including gray swap,
preservation of unrelated DAC entry, PAS restored, mode/layout/alias
refusals, AC mode refusal, incorrect attribute/DAC/mask readback,
palette drift after BIOS reads, Q-only wait and DOS restore.
Mock is not native BIOS behavior or timing evidence. Actual DOS
Watcom/86Box pending.

Native Windows unchanged except build marker; no PALWIN31 rebuild
needed. Next: incorporate candidate planar mode/palette lifecycle
and DDI object/bitmap dispatch in traceable stages, audit native code
segments. Native v0136 remains fallback. Preserve v0133 performance
backlog and second chipset milestone (S3 Trio64 candidate).
