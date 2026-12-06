# Palettium v0170 — faster masked pixels, VGA fills and cursor

Read docs/v0170-planar-pixel-cursor-speed.md, HANDOFF-v0167.md,
HANDOFF-v0165.md, HANDOFF-v0162.md, HANDOFF-v0159.md, VALIDATION.md.
v0167 native color Paintbrush and warning/error dialogs confirmed;
only existing Program Manager group icons monochrome. Test fresh
icon before modifying driver; .GRP stores icon masks. Brush speed
unusable. Log 2180 screen Pixel writes, 1327 scanlines, 753 cursor
shows, 66 DIB calls. v0168 generic masked byte provider + DDB,
v0169 hardware mode-2 masked pixel and solid fill, v0170 shared
grouped cursor rows and short packed fills. Actual VGA model validates
latches/masks/restore, exact I/O reductions, cursor block restore.
Native v0170 retest pending. Preserve shared architecture, INDEX8,
8 KiB code reserve audit, no routine map. No DOS switch experiment.

Host validation: final full test-all 217 PASS reports; ASan/UBSan
cursor, VGA and native-wrapper pass (LSan unavailable).
