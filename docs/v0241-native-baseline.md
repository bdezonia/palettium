# v0241 — first complete Watcom master-build baseline

## Native evidence for v0240

The user's actual native build log is preserved verbatim at
handoff/evidence/v0240-native-NATIVE.LOG. The first run of the master
build on the user's Open Watcom installation completed every job:

    133 passed, 1 failed, 134 jobs
    FAIL: build windows/win31/PALPROBE.DLL: exit 1

The two complete donor-free display-driver builds passed with their
existing resource/link audits. All other native build recipes passed,
including the DOS readers/diagnostics and the VxD probes/packers.
Every one of the 99 compile-only jobs passed: 44 checks in the
16-bit model, 55 checks in the flat 32-bit model. In particular the
shared VGA/ET4K guest port and memory dispatch, initial-image seed
and publication, registry, map, scalar Win386 I/O, and page modules
are now verified to compile under actual Watcom. Compile-only
qualification is not a native link/runtime qualification of the
future VDD.

## Correction

The Win16 probe is the original PALPROBE.DLL, not the unrelated
PALPROBE.386 which passed. Line 56 in windows/win31/palprobe.c was a
stray Markdown closing code fence (three backticks) at end of file.
All reported E1061/E1026/E1009 diagnostics from that job are a cascade
from those invalid source tokens. Remove only that line. No change to
the ABI function, DLL initialization, flags, link recipe or VxD.

The host master suite now builds and runs the actual historical
PALPROBE C source through the existing minimal Win16 header shims.
Checks its expected ABI bitmask based on host sizes and LibMain
success; not a claim that a host compiler models the Win16 ABI.

One additional nonfatal warning in the uploaded log:
common/rgfx.c(126) W124, flat 32-bit object-capacity comparison.
The old test compares rg_offset (unsigned long) against an all-ones
size_t limit cast to rg_offset. In equal-width native flat code the
comparison is always false. Replace it with an equivalent unsigned
conversion round-trip. Reject capacity if converting to size_t and
back to rg_offset loses information. Still rejects too-large linear
objects on narrower size_t; no chipset/OS conditional or reduction in
the safeguard, no effect on banked callback initialization. Host
geometry test checks a valid tiny object and the truncation refusal
when size_t is narrower (the latter cannot run on a same-width host).
The actual post-fix Watcom warning result is not yet observed.

## Native follow-up

Apply over v0240. To rerun the whole native baseline:

    make native-all

If only checking the original failing target:

    sh windows/win31/build-win16.sh

The complete run additionally verifies the warning cleanup in both
models and confirms all audited products. Report the count or send
the new build/native-check/NATIVE.LOG on failure. No reason to copy
these files into the VM, alter SYSTEM.INI, or repeat PALBACK.

Next development boundary is independent initial system/guest
video-state authority and bootstrap transaction from v0239. The
native backing lifecycle passed earlier, and v0240 has now qualified
actual native compilation of the existing shared code. Neither
establishes exclusive video ownership in Windows. Keep native
experiments isolated and the actual OEM VDD configuration unchanged
until ready for an independent replacement. No S3 OEM acceleration
debugging or VESA.

Full host test-all completed: 326 PASS entries, exit 0. Strict C89
syntax checks and focused tests passed. Actual native v0241 result
still pending. See handoff/evidence/v0241-host-*.log.
