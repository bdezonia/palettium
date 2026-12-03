# v0135 — capture-friendly ET4KTEST

The v0134 graphics wait ended on any key, interfering with the 86Box
Ctrl-Esc workflow for taking screenshots. Console output also required
manual transcription. v0135 deliberately changes the DOS diagnostic only,
plus the standard Win16 build marker. No mode catalog, bank logic,
renderer, native Win16 activation or performance change.

Build `sh dos/build-et4k.sh`, copy the new ET4KTEST.EXE to a writable
directory in the disposable DOS VM, and run `ET4KTEST 512 800` (matching
the actual ET4000AX VRAM size; 1024 is also accepted). The original
v0134 admission checks remain in force. Do not use this within Windows.

* Wait for the graphics test pattern. Use the 86Box screenshot workflow
  while the display stays active. Esc, Enter, Space, unrelated keys and
  extended-key scan codes are ignored. Only ASCII Q or q exits the
  graphics wait. Failure before graphics display returns directly to DOS.
* Press Q/q to restore DOS. Copy ET4KTEST.TXT and the screenshot back.
  The report is written to the **current working DOS directory**, not
  necessarily the EXE directory, and overwritten on each invocation.
  Save each report before starting another test. INFO and invalid usage,
  BIOS refusal, readback failure and successful runs all log.
* A fresh report begins with PALETTIUM ET4KTEST BUILD v0135 and arguments.
  Preflight is flushed before mode entry; a checkpoint is flushed during
  the graphics wait without printing to the graphics display. After Q,
  the program records the restoration and final status, then closes
  the report. If file creation fails, it refuses to start; write/close
  errors are reported to the console and cause failure. Return to text
  before copying. A logged PASS does not establish visual correctness.

Host integration tests simulate DOS register/BIOS/aperture services and
keyboard input. The build generates a host-only source copy with a
read/write aperture-direction annotation for proper mock bank mapping.
It exercises Q and q, ignored Escape/Enter/Space/extended sequences,
flushed checkpoints, fresh logs, failed mode/readback, INFO, invalid
arguments, and inability to open the report. No native BIOS or keyboard
behavior is claimed from host tests. The v0134 native test remains
pending, and the Windows build marker is v0135 for future native builds.
Existing v0133 fallback and performance backlog remain unchanged.
