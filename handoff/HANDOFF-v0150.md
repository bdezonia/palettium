# Palettium — v0150 driver names

v0149 native test reported good by the user; no actual v0149 log or map
supplied. Retain working PALWIN31.DRV as fallback. User requested
canonical 8.3 filenames and PALLOG.TXT after large-code validation.
Read docs/v0150-driver-names.md and HANDOFF-v0149.md. Native combined
ET4000AX Windows 3.1 build is now PET4K31.DRV, map PET4K31.map.
Same build scripts, same internal NE DISPLAY module name and same
large-code/48 KiB packing/8 KiB reserve audits. Log is C:\PALLOG.TXT;
PALBOOT.res remains the donor splash resource. Feature selection is
independent of the driver name. Other targets reserve the P+hardware
+OS convention with OS IDs 31, 3W, 95, 98; no unsupported native
mode or platform advertised. Historical evidence retains its filenames.

Clean host test-all: 185 PASS messages. Native test: complete build from usual script, copy PET4K31.DRV,
change only [boot] display.drv=PET4K31.DRV in SYSTEM.INI from DOS.
Keep current mode/VDD/Palettium keys. Check Enhanced smoke and send
PALLOG.TXT and PET4K31.map. Native actual segment headroom and
v0150 runtime remain to be recorded. No routine Standard repeat.

Next: after naming smoke, consolidate native target dispatch before
shared text/cursor/DIB and native planar activation. Preserve source
elegance, packed fast paths, no VESA, second chipset S3 Trio64.
See HANDOFF-v0148.md for object realization and v0149 for code model.
