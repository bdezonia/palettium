# v0370 VxD text observation

**Native PASS.** The [original VM report](evidence/v0370-auto.txt) confirms
38 timer firings, 38 VM events and three changed frames accepted and painted
in the background in the correct order. Both markers were recognized.
Arming and stopping succeeded with no reported errors. No repeat is required.

The full source package already includes all changes through v0370 and the
cleaned README. The next version is v0371. See the [integration plan](NEXT-PHASE.md).

## Distinguish the three configurations

- **Current lab.** The working stock Windows VDD and configured grabber remain
  in place. PALPM.386 is an auxiliary VxD, private ID 7E51. PALGRAB.EXE is a
  separate viewer. The DOS program supplies the baseline and starts and stops
  observation. No DOS interrupt observer runs in /AUTO.
- **Native reference.** Preserve the previously tested system-only PALVDBG.386
  for comparison. See [v0310](HANDOFF-v0310.md). Do not add it to the stock
  lab or infer that it was installed alongside PALPM. The earlier PALRET RAM
  exclusion experiments are separate. No configuration change is requested.
- **Release target.** PET4K31.DRV is the ET4000AX display driver. The replacement
  VDD and matched grabber are unfinished. PALVRAW.386 and PALGRAW.386 are
  raw link outputs and must never be installed. This archive contains source,
  not the owner's installed binaries or a VM image.

## Reproduce the successful test only if needed

Use the existing disposable stock-VDD 86Box snapshot with PALPM.386 already
configured on ID 7E51. Save a rollback snapshot before replacing PALPM.
Use non-sensitive text and one windowed DOS prompt. Do not switch to full screen.

    cd ~/dev/palettium
    make -f makefiles/Makefile.videoregisters grab-dos

Copy build/vxd/PALPM.386, build/dos/PALDISP.EXE and tests/exes/PALGRAB.EXE to writable A:. Exit Windows completely. From real DOS run

    COPY A:\PALPM.386 C:\WINDOWS\SYSTEM\PALPM.386
    WIN /3

No SYSTEM.INI changes. Keep PALVDBG.386 and the configured display driver and grabber unchanged. In a windowed MS-DOS Prompt run CLS then A:\PALDISP /AUTO. At the AUTO message leave DOS waiting, switch to Program Manager and run A:\PALGRAB.EXE /AUTO. Return to the real DOS prompt and press Space once. Leave it active until AUTO DONE or INCOMPLETE (about 18 seconds if armed). Wait two seconds and close PALGRAB with Alt+F4. Return A:\PALDISP.TXT even on refusal. Esc before Space cancels the run. Revert the snapshot if startup or operation fails.

v0369 verified three ordered screens and four background changes with no drain. /AUTO reuses the screen workload without a DOS interrupt observer. The sender publishes one baseline and arms the lab after Space. New frames come from PALPM VM timeouts and priority events. The viewer still polls private ID 7E51. PALPM requires current non-system VM identity, matching low and high page frame numbers, user-accessible low mappings, mode 3 page 0 with the expected dimensions, a B800 physical frame above conventional memory, an exact initial text match and stable frame identity. No remapping or hardware writes. Changed frames disable the stale cursor and retain the seeded glyphs and palette. The active VM and run cookie guard callbacks. Normal stop cancels an outstanding timer. VM termination clears observation rights. Event count capped at 120, changed images at 60. This isolated prototype is limited to text cells and a seeded DOS session.

Expect arm=3701 work=0 stop=3702, nonzero fires and events, changes>=3 stage=0, markers=3 transient=7 ordered=3. Work -1 means the workload was skipped. Stage 1 current VM or alias range, 2 BIOS data area mappings, 3 text mode, 4 low B800 mapping or physical aperture, 5 high B800 mismatch or unavailable, 6 changed mapping or unstable copy, 7 baseline mismatch or exhausted ticket, 9 timeout allocation. Stage 0 and arm=0000 can indicate an old provider or a rejected precondition. A timeout with no event warrants checking dispatch context. Do not loosen mapping checks to force a pass.

The native LE packer passed. The 32-bit Linux test executable was unsupported on this host. An adapted x86-64 assembly fixture with stub VMM calls checked the timer, priority event, stale token refusal, duplicate suppression, cancellation and emitted checksum. The subsequent native /AUTO run passed on the maintainer’s VM. It did not exercise discovery without the DOS seed, guest replacement, graphics modes or native .3GR installation.
