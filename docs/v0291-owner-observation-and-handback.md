# v0291 — distinguish passive reads from owner provenance loss

## Actual v0290 native evidence

Screenshot 7E:A0, green 05h, red 02h, after Windows returns to a
DOS prompt. BOOTLOG(8).TXT is 779 bytes and identical to (5)..(7).
The initialization/route publication checks passed; the physical
owner map still has a valid register shadow but its epoch was
invalidated between startup and the A000 request. This rules out
a failed seed as the immediate cause. In particular this is not
an unqualified aperture layout or attempted physical map yet.

User reports the VM rebooted during a subsequent batch copy of
BOOTLOG. It is unknown whether the reboot was a delayed VMM
fatal-exit consequence, incomplete handback, or unrelated. Do not
infer healthy DOS merely from seeing its prompt. Do not write
files or run another Windows session after the fatal exit. Save
the screenshot promptly, cold restart first, then collect the
log, preferably by extracting it from the stopped disposable
VM disk image. Keep backups of the VM and disk image.

## Shared observer: passive CRTC reads

Current mapper routes standard passive reads and unknown
extension events through different paths. Previously the
inactive CRTC address (as determined by Misc IOAS) and the
known read-only CR22 latch register were routed through the
unknown extension path and invalidated the owner epoch. No
VRAM write or decoder change is implied by these reads. IOAS
selects one CRTC I/O pair; refer to FreeVGA CRT Controller
Registers, https://uchicago-cs.github.io/pintos/specs/freevga/vga/crtcreg.htm
and the existing native CR22 read-only latch qualification
and tests. The historical CHIPS 82C451 technical reference
describes CR22's read-only function. See:
https://www.bitsavers.org/components/chipsAndTech/82C451_Integrated_VGA_Graphics_Controller_Rev2.1_199006.pdf

Make this explicit in the selected hardware adapter ops. Both
current qualified VGA/ET4K adapters opt in, not every future
chipset. Only inactive CRTC selector/data reads and active CR22
reads are covered. Verify current Misc and, for active CR22, the
current selector via the already approved ordinary readback path.
Return the actual original byte unchanged. No other unknown
extension reads, writes, mismatched selectors, or uncertain
configuration become qualified. Readback mismatch still loses
provenance. No new memory access or port grant. This correction
is justified independently of which specific I/O invalidated the
native epoch; the current screenshot does not identify that I/O.

## First causal observation

Previously an epoch could be lost silently, with the reason erased
by normal later activity before the eventual page request. The
shared owner map now retains its first loss reason, port, direction,
effective indexed register (where applicable), and actual event
value. Later observations never replace that evidence. Fresh
verified seed/clear starts a new epoch. No loss record is authority
for admission. Exact old fence/quarantine rules remain.

If the eventual page fault refuses due to a retained loss:
- Left C1..C8 = read; D1..D8 = write. Low nibble:
  1 selector/readback mismatch, 2 data readback failure,
  3 configuration contradiction, 4 unknown AC phase,
  5 unknown extension event, 6 contradictory read,
  7 reset refresh failed, 8 inactive CRTC write.
- Right = low byte of the I/O port (e.g. CF means 03CF).
- Green byte = effective register index for indexed data ports
  (or attribute index), otherwise the read/written byte.
- Example C5:D5 green 27h = unqualified read of active CR27.
  C6:CC green xx = Misc read contradicted the shadow.
  7E remains for an epoch issue without retained loss.
  E0..FF and existing 70..7D retain prior semantics.

## Failed-exit evidence

The existing page callback fatal path calls nonreturning VMM
Fatal_Error_Handler. Normal retry is not returned for an
uncompleted map. Existing VMM terminal callbacks must not
recursively invoke the fatal handler. The frozen trace previously
hid all subsequent shutdown information. In explicitly traced
lab builds ONLY, independently preserve the result of the real
System_Exit path in the red LEDs, without overwriting the first
failure's hex or green display. Red low nibble remains original
freeze reason; high bits:
- 20h = System_Exit returned OK without a verified entry restoration.
- 40h = verified immutable entry restore and successful release
  through the real teardown route (not proof of healthy DOS).
- 80h = exit failure (sticky, including nested terminal failures).
- zero = no corresponding exit result observed.

No forced teardown success or new VMM calls. This is evidence,
not a repair of the spontaneous reboot. A cold restart after even
apparently good fatal handback remains prudent.

## Validation

Host 129 PASS lines including chipset-boundary audit; native
14 PASS lines plus all three LE packer tests. Both selected
boards: read inactive CRTC and active CR22 before or after page
admission without VRAM/latch/coverage changes; unknown indexed
read closes exposed pages, leaves exact first-cause evidence;
actual Misc contradiction during passive probe refuses before
grant. Debug sink preserves old failure while recording sticky
exit status. Both traced 32-bit selected graphs link, no chipset
dependency in Windows. No Open Watcom or 86Box in host workspace.

## Native run

Apply over v0290, same build/pack parameters, same PALVDBG.386
name and repaired SYSTEM.INI. Use a disposable backed-up VM.
Cold boot WIN /3 /B, take full status bar screenshot (including
red/green LEDs) on return; if it fails, cold restart or power off
before copying anything. A screenshot is sufficient if no fresh
log is available. If actual desktop appears, normal exit without
DOS apps or grabs; still qualify normal handback separately.
