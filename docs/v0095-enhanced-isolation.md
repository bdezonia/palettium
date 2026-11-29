# v0095 — Enhanced runtime isolation

## Evidence

Operator reports v0094 Calculator and Clock minimize/maximize/restore work
in Standard mode, but both hang in 386 Enhanced mode. The previous
batching-off run still hung; cursor timer-off was unusable; heavy HangTrace
suppressed the hang in one trial. These observations do not prove a race.

## Experiment

The combined PALWIN31 binary reads EnhancedRuntime only on its Enhanced
route (default 2). All original startup authorization and OEM configuration
checks are unchanged. Invalid values outside 0..2 reject activation.

- 0: startup only, including the original VDD selector query. No INT 2Fh
  installation/removal, native USER resolution, repaint permission handling,
  or foreground recovery. The mouse timer and all raster paths remain intact.
- 1: install the existing observer and retain foreground recovery, but do not
  resolve USER or arm repaint. The assembly remains linked, but the foreground
  C bridge and UserRepaintDisable do not dispatch the native repaint policy.
- 2: existing full experimental observer and native repaint path.

Standard mode also ignores the native repaint permission callback, which had
previously updated inactive state. No renderer, cursor or hardware changes.

Use a disposable snapshot. Keep RenderTrace=0, HangTrace=0, CursorTimer=1,
CursorScanBatch=0. First try EnhancedRuntime=0 and repeat Calculator and Clock
window controls. Exit Windows normally if possible. Do not launch DOS prompts
or switch VMs at levels 0/1: automatic desktop restoration is not supported.
Only if level 0 works, repeat at level 1; level 2 is the existing failing
baseline. Restart Windows after changing the setting. Preserve authorization
keys and existing VDD/grabber configuration. A failure with 0 excludes the
Palettium hook and native repaint implementation as necessary conditions,
not the OEM VDD, virtualized hardware or Enhanced cursor callback environment.
Success at one level is evidence, not proof, of a timing-sensitive cause.

Host route tests exercise the actual C activation/Disable/permission paths
with mocked platform services. They do not validate native interrupt timing,
Watcom code generation or VDD behavior. No native compiler or VM is available
in the development container.
