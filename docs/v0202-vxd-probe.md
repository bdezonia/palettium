# v0202 — first independent Win3.1 VxD milestone

## Scope

`PALPROBE.386` is an opt-in, static, non-display loader probe. It is
NOT a VDD, grabber, accelerator, or dependency of a Palettium DRV.
It neither requests a device ID nor provides a service table, VM API,
port trap, I/O, interrupt handler, memory mapping, or video ownership.
It makes no VMM service calls. Existing VDD and grabber remain installed.
This isolates the 32-bit ring-0 toolchain and loader from video policy.

The adapter in `windows/win31/vxd/` is independently authored. Its
56-byte Win3.1 DDB is writable resident data and is exported by ordinal
1. It identifies SDK ABI 030Ah and probe version 1.00; ID is zero.
The selected initialization order is explicitly 7FFFFFFFh (late; no
ordering dependency), not a claim about a DDK macro's numeric value.
There are no other DDB entry points. All notification numbers, including
unknown ones, succeed without acting. The 32-bit near control procedure
preserves general registers and flags except CF, passes EAX on the
stack to a freestanding C89 cdecl function, unwinds the stack and maps
its zero status to carry clear. This pure function has no data accesses,
so no additional segment setup or runtime library is necessary. When
adding actual state later, validate DS/ES, direction flag, stack limits,
reentrancy, locks, initialization and VMM service ABI; do not assume
ordinary C process semantics in ring 0.

Build uses WASM, WCC386 (386 flat, stack checking/default libraries off),
and WLINK `system win_vxd`, not Win16 WCC or the Win386 extender.
A narrow independently implemented LE audit checks format/target,
ordinal 1, writable resident DDB, absent imports/API/services, and the
32-bit loader relocation to resident executable control code. It also
checks the control prologue. It is not a general executable verifier,
disassembler, or safety proof; it does not prove the C call or VMM ABI
works natively. Some Watcom builds historically left the Win3.x header
SDK field blank; only the omitted 030Ah field can be stamped, after
structural validation, without changing executable data or fixups.
Other inconsistencies fail closed. A failed build removes the candidate.

## Native test (one existing Enhanced VM, no display driver rebuild)

1. From the repository root, with the same Open Watcom v2 environment:

   ```sh
   sh windows/win31/vxd/build-probe.sh
   ```

   This should create `build/vxd/PALPROBE.386`. Expected audit PASS.
   If linking or auditing fails, send the full terminal output; do not
   install a failed/stale file. No Watcom tools or VM are present in the
   development shell; this is an initial native build trial.
2. Snapshot your known-good Enhanced VM (S3 software or ET4000, either
   is fine); exit Windows. Copy `PALPROBE.386` to its Windows SYSTEM
   directory. Save a copy of SYSTEM.INI before editing. Add only:

   ```ini
   [386Enh]
   device=C:\WINDOWS\SYSTEM\PALPROBE.386
   ```

   (Add the device line inside the existing section; adjust path if
   needed.) Do not remove/change the current `display=`, VDD, grabber,
   Palettium settings, or DRV. Keep S3Accel=0.
3. Rename any old BOOTLOG.TXT (WIN /B appends). Start `WIN /B` from DOS
   as usual in Enhanced mode. Confirm Windows reaches its desktop.
   Open a DOS prompt and return, then exit Windows cleanly to DOS.
   Send the fresh BOOTLOG.TXT and build output with the outcome. Startup
   logging may not log every individual callback; boot success alone
   is not independent proof of every control event. Look for PALPROBE
   load/initialization evidence rather than assuming it ran.
4. Remove the added device line and optionally the probe file. In case
   of any startup fault, restore SYSTEM.INI from DOS (or revert VM
   snapshot) and boot the known-good configuration. Do not troubleshoot
   OEM acceleration or change other display components.

Host test: C89 compilation exercises arbitrary notifications; synthetic
LE fixtures validate acceptance, malformed rejection and narrowly scoped
header stamping. Stub-tool shell tests exercise build/audit cleanup.
Neither a fixture nor a host binary is a native .386. Actual 32-bit
Watcom assembly, link and Windows boot remain pending.

## Resource decision from v0201 discussion

The maintainer's PALSTR.TXT dump identifies the donor-private named
`STRINGS` resources 1000 and 1010 as startup failure messages (VGA
initialization failure and unsupported adapter respectively). They are
console-style messages with CR/LF padding and a DOS `$` terminator,
not OS string-table assets consumed by Palettium. No Palettium source
references them. Omit both permanently from the original resource
profile; implement our own failure reporting if later required. No
copy of the donor payload is needed or shipped. Existing generated
resources and display driver binaries are unchanged in this batch.

## What follows

After confirming loader acceptance, design a diagnostic using only
public VMM services with demonstrable read-only results, and confirm
exact Win3.1 service/control contracts. Keep the future video-context
model portable and host-tested. Do not claim this probe replaces a VDD;
real VDD and matched 3GR work waits for the ownership/lifecycle ABI.

References for interface facts (no SDK sample implementation copied):
- Peter Norton, Writing Windows Device Drivers (1992), ch. 9, DDB/control:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
- David Thielen, Writing Windows Virtual Device Drivers (1993), ch. 10,
  Win3.1 DDB structure/SDK version:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1993.pdf
- Open Watcom v2 Linker Guide, WinVxD and SEGMENT directives:
  https://open-watcom.github.io/open-watcom-v2-wikidocs/lguide.html
- Watcom issue 310, Win3.1 static LE and DDB/header loader details:
  https://github.com/open-watcom/open-watcom-v2/issues/310
- LE field layout (Open Watcom format definitions, interface facts):
  https://github.com/open-watcom/open-watcom-v2/blob/master/bld/watcom/h/exeflat.h
- KB Q119066, WIN /B and BOOTLOG.TXT:
  https://www.betaarchive.com/wiki/index.php/Microsoft_KB_Archive/119066
