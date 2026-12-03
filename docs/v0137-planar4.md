# v0137 — first planar INDEX4 storage bridge and DOS probe

## Accepted baseline and additional ET4000 modes

v0136 native 800x600x256 Enhanced desktop passed (user reports works well,
screenshot 800x600, BIOS 30h, GDIINFO 800x600, PDEVICE pitch 800).
Subsequent switch log shows three BG/FG transitions, three recoveries and
three completed native repaint calls; 78/78 permission counters; zero
point failures or cursor rejects/mismatches; hook removal and BIOS
restore. No explicit separate visual comment on switch run; log does not
prove absence of every visual artifact. v0136 remains native baseline.
Map primary 64127 bytes (1409 free), secondary 9093 (56443 free),
DGROUP 0x601c=24604; KERNEL-only imports. No Win16 behavior change in
v0137 beyond marker; no native rebuild needed for this DOS step.

Tseng Labs ET4000 Graphics Controller Data Book (1990), table 1.1-1,
sections 3.1.2, and native BIOS tables:
https://www.dosdays.co.uk/media/tsenglabs/Tseng_Labs_ET4000_Graphics_Controller_1990.pdf
The catalog identifies 25h (640x480x16), 29h (800x600x16),
37h (1024x768x16), 2Dh (640x350x256), 2Fh (640x400x256),
2Eh (640x480x256), 30h (800x600x256), 38h (1024x768x256).
Standard VGA mode 12h is 640x480x16. 38h requires at least 768KiB of
visible storage, so test on a known 1MiB board; not enabled now.
37h needs 98304 addresses per plane, beyond a single 64KiB window.
29h requires 60000 addresses per plane, fits one 64KiB window.
These are documented candidates, not blanket ROM/board support.
Some DAC/BIOS combinations support high color via Tseng BIOS AX=10F0h
(see https://fd.lod.bz/rbil/interrup/video/1010f0.html); investigate the
actual board/DAC before requesting or advertising these modes. No VESA.

## Design

First support **VGA mode 12h, 640x480x16**, not another INDEX8 resolution yet.
Native planar memory is not a packed INDEX4 framebuffer. Four bit planes
store 8 adjacent pixels at each aperture address, bit 7 at left, plane 0
the low color bit. For logical packed offset j, physical address j/4
and bit-pair shift 6-2*(j mod 4). Logical byte high nibble is left pixel.
Translate with four plane reads; writes preserve all other six pixel bits
per plane by masked update and only write changed plane bytes. The shared
renderer sees packed INDEX4, 320 logical bytes per row, 153600 logical and
total physical visible bytes. Each plane has pitch 80 and 38400 visible
bytes. No Win16 pointer or chipset port I/O in the mapping module.

The new `hardware/vga_planar/planar4.[ch]` is a generic storage provider,
not a new OS driver. `pal_planar4_bind` requires a mode already established
and solely owned by the caller; width divisible by 8, dimensions <=32767,
plane pitch*height <=65536, both callbacks present. No bank extension or
padded physical rows yet. Caller owns provider state and lifetime.
No changes to RG_Device, RG_PixelOps, RG_Hardware or common raster code.
No acceleration claim: repeated plane register and byte transactions can
be slow. Later add group/row block transfers, latch/mask hardware methods
with identical raw semantics and measured workloads. Do not put planar
register toggles into the shared software geometry renderer. The future
ET4000 backend can compose this provider; W32 and S3 can reuse it.

## DOS test

Build `sh dos/build-planar.sh` (Open Watcom v2). Copy
`build/dos/PALPLAN.EXE` to writable directory in disposable reference
86Box VM with actual VRAM confirmed. In plain DOS mode 03h, run
`PALPLAN 512` (or 256/1024 for actual configuration).
Require BIOS AH=0F mode 12h, planar SEQ04, GC05 read/write mode 0,
GC06 A000 64KiB aperture, expected CRTC pitch/addressing fields before
writing VRAM. If mismatch, report rather than bypass checks.
Then set GC enable set/reset=0, rotate/replace=0, bit mask=FFh.
Read map select selects one plane, sequencer map mask enables one
plane. All register I/O and far aperture accesses remain DOS-local.
References: IBM VGA/XGA Technical Reference (May 1992), VGA write pipeline;
https://bitsavers.trailing-edge.com/pdf/ibm/pc/cards/IBM_VGA_XGA_Technical_Reference_Manual_May92.pdf
and FreeVGA Graphics Controller register descriptions:
https://courses.cs.vt.edu/~cs3204/fall2007/pintos-stanford-anon/specs/freevga/vga/graphreg.htm

Write all logical visible bytes via common storage callback and independently
verify all physical plane bytes by reconstructing expected individual bits,
then verify logical readback. Show 16x16 color tiles (40x30 each), color
indices (column+row) mod 16, bright border. Check every tile center with
BIOS INT 10h AH=0Dh after all drawing, independently of direct plane access.
BIOS default 16-color mapping retained (attribute controller and DAC not
reprogrammed). No text printed while graphics active. Wait for Q/q only,
ignore other keys and extended scan pairs; take screenshot with 86Box.
Restore mode 03h also on failure. Report PALPLAN.TXT in current writable
directory, overwritten each run, includes raw registers, results, restored
mode and exit code. Copy report and screenshot after Q. If mode/refusal
or raw readback failed there is no chart; send report anyway. This is
a correctness probe and may take time on the VM.

## Validation and next step

Host independent full physical layout oracle with 640x480, 800x600,
exact 64KiB plane (1024x512), invalid geometry/oversize and missing hooks,
all 16 ROPs, neighbor bits, row/address boundaries, unused tails, shared
fill/line/overlap. Separate mock DOS service test runs actual chart probe
(host-only aperture direction annotations), independent BIOS readback,
Q-only exit, raw plane alias, bad registers and mode refusal. Real DOS/
Watcom results pending. Do not install a Win16 planar driver yet.

After DOS proof, integrate explicit plane-aware hardware lifecycle and
mode/format plan; DDI color policy must support 16 colors (non-system
palette), GDIINFO planes/depth, physical-object mapping, 1/4bpp DDBs and
DIB, device transfer, cursor, VDD and ownership need independent tests.
Do not conflate four hardware planes with the DDI wire representation.
The already-tested packed INDEX4 renderer is a building block, not native
GDI support. Only after native evidence advertise further planar modes.
Retain v0133 performance backlog unchanged; actual pixels lag on selection
drag compared to MS VGA; neither maintains dashed drag outline.
