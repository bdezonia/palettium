# Palettium — v0145 staged target integration

Read HANDOFF-v0144.md, HANDOFF-v0143.md, VALIDATION.md and
docs/v0145-planar-targets.md. These retain the project mission, native
evidence, measurement and packaging conventions, and later chipset goal.

v0145 integrates staged 640x480 INDEX4 mode-12 screen, small/huge
4x1 DDB and mono 1x1 DDB routing. Existing RG_Device, bitmap providers,
Pixel/ScanLR and ROP3 renderer reused. Explicit physical mask colors,
solid pattern, overlap-safe equal-view identity, refusal of conflicting
selectors/headers, source-independent operations. Native INDEX8 unchanged
except marker. Host-only; no new native driver build or runtime claim.

Next v0146: staged physical objects/DRAWMODE, mono dither, resolved
tile transfer and geometry. Then text/cursor/DIB and Win16 mode/VDD
lifecycle, exact capability admission and private DDI layout validation.
Keep native v0136 fallback, Enhanced routine testing and map/import
audit (primary only 1409 bytes free); do not advertise planar yet.
S3 Trio64 software baseline then real acceleration; no VESA.
Preserve performance backlog (Paintbrush selected pixels lag vs VGA,
neither maintains dashed outline; slow planar scalar accesses).
Emulated performance is not real hardware performance.
