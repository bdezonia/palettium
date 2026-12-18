# v0280 — concrete system-only native selected platform

Read docs/v0280-native-system-lab.md and NEXT-PHASE.md. Actual native
provider now chooses explicit base VGA 256KiB or ET4000AX 1MiB board,
uses PG_SYS and native frame services. Common Win386 scope uses actual
native entry provenance, sole system VM, current handle and reentry
checks; conditional clean single-CPU lab authority, PM alias proof
still needs native qualification. BIOS text BDA witness, full verified
startup, native owner I/O/page, same-owner focus, DOS VM creation veto,
Sys_VM_Terminate retains registration, System_Exit restores untouched
original VRAM/registers and exact video BDA before release; no other
VM, no grabber/API/message/modtime fabricated.

Strict real resident GNU graphs both board profiles now have only
PAL_VDD_CHECK_UPDATE_SOON_SVC unresolved. Explicit lab-only terminal
refusal for unknown service yields fully resolved GNU graphs; not
a real supported ordinal. Raw Watcom recipe now has a real platform
(no --platform external input). Required next evidence:
  python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab
Preserve PALVRAW.386 and PALVRAW.MAP under build/vdd-raw/et4k/ or
compiler/linker errors. DO NOT INSTALL. No Watcom here. Next use raw
actual artifact to develop and audit replacement LE compatibility
packer, then actual disposable system-only boot; qualify native
PM/port/page/shutdown, essential services and matched grabber, DOS
guests later. No repeat D000 probe.
