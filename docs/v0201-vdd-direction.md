# v0201 — VDD and grabber independence: architecture research

## Starting point: original resources accepted

Native S3 Trio64 Win3.1 Enhanced (software mode) log supplied by
maintainer starts PALETTIUM BUILD v0200 S3 TRIO64 ORIGINAL RES.
640x480x8, 4096 KiB, mode 69h, acceleration request 0. Enable0
success; 193 cursor accepts, zero rejects/mask mismatches; 4296
BitBlt, 2572 text and 934 Pixel calls, all recorded point failure
counters zero. One BG/FG pair, one restore callback, capture,
suspend and replay, zero restore errors, layout/cursor waits and
retries; normal hook removal and BIOS mode 03h restoration.
Maintainer reports extensive visual testing good so far, not
exhaustive resource coverage. Native ET4000 original resource
test not yet explicitly reported. Two private donor STRINGS
entries absent without observed failure in this session.

v0201 makes original resources the default complete-build route.
It does not change runtime C, so the v0200 original-resource
marker remains expected. Retain donor control explicitly, keep
S3 Enhanced acceleration disabled. No further native testing
requested on this shell/documentation step.

## Evidence and implications

The stock Windows 3.1 VGA VDD tracks/paginates VRAM and can grant
temporary memory-controller ownership to a background VM while
Windows retains display-controller ownership. It cannot generally
support >256 KiB SVGA framebuffer drivers (Microsoft KB Q80901).
The Windows 3.0-compatible VDDVGA30.386 supplied with Win3.1 is a
possible stock control, avoids the same demand-paging architecture,
but extended register banking/mode restoration, grabber version
matching and correctness on our SVGA targets are unproven.
Do not switch existing working VMs to it automatically.

We do not need to reproduce the complex CRTC/MemC split as our
initial goal. A conservative exclusive physical owner plus
separate software backing of virtual DOS sessions is far easier
to reason about. It still requires robust BIOS, port and memory
virtualization; the DRV shadow is not a complete DOS VM state.

The VDD and 3GR are a coupled interface, not necessarily an
implementation split by hardware. The Windows 3.0 virtual-device
adaptation guide chapter on VDD functions and grabber functions
documents historical control/API interfaces; version 3.1 adds
behavior. Do not guess 3.1 service table ordinals or structures
from the 3.0 guide. Confirm version-specific ABI before native
replacement, including WINOLDAP caller and message-mode services.

### Three approaches

| Route | Merits | Limitations |
|---|---|---|
| Stock VGA/legacy VDD | Ready-made OS virtualization; useful control | Limits, compatibility and undocumented extended state |
| Auxiliary VxD | Learn VMM safely with existing display owner | Cannot assume a second VxD can override the first VDD's trapping/ownership |
| Original VDD + matched grabber | Independent, common policy and hardware callbacks | Largest effort, must implement mandatory Windows and VMM services |

Recommendation: first establish a **non-display probe VxD** running
alongside existing stock/OEM VDD as a toolchain and ABI milestone,
without intercepting video I/O or altering VM state. Then an
original VDD, if its exact required service and control contracts
are established. The probe is not a production companion and not
a replacement for VDD. Avoid patching or hooking private OEM APIs.

Open Watcom documents native 32-bit x86 VxD linking with
`system win_vxd` / `format windows vxd`; static devices are
the Win3.1 route. `win386` is the extender executable format,
not the VxD target. Toolchain feasibility is promising, but no
native VxD has yet been linked or run by Palettium. Build an LE
descriptor/control entry and audit it; use 32-bit freestanding
C89 for portable state logic, assembly for VMM register ABI and
calls. A native VDD cannot link a 16-bit DRV object or use the
Win16 KERNEL, USER or DOS API as ordinary C runtime services.
Locked resident state and code, stack limits, errors, reentrancy,
VM state lifetime and VMM services need explicit handling.

## Proposed module boundaries

- Hardware register primitives: explicit port I/O via existing
  platform interfaces; baseline VGA register context, extension
  capture/restore, bank semantics, VRAM transfer and mode state.
  The extension is small and chipset-specific.
- Shared video-state model: portable C89, per-VM contexts with
  register/VRAM/palette validity, logical dirty regions, display
  ownership and epoch; no VMM handles or selectors in renderer.
- VDD OS adapter: VMM initialization/control dispatch, service
  table/device ID, VM handles and lifecycle, virtual port/INT 10
  handling, VM memory mapping, notification/physical ownership.
- Display DRV bridge: versioned capability negotiation and explicit
  permission/suspend/resume; no native hardware writes without grant.
- 3GR adapter: WINOLDAP ABI, query/snapshot virtual display, dirty
  updates, text attributes/fonts, cursor, capture and release.
  A private versioned VDD/3GR protocol is fine when both sides
  are our own, but Windows-facing exports/ordinals are fixed ABI.
- 2GR: Standard mode separate real-mode lifecycle, to be considered
  after Enhanced; may reuse hardware state logic where practical.

The first virtual DOS support target is text (B800/B000, cursor,
attribute, VGA text register effects, BIOS mode changes), no silent
pretence that arbitrary planar graphics work. Unsupported modes must
fail safely or require exclusive fullscreen access, via the
documented OS mechanism once established. Never let a background
DOS VM write physical Windows VRAM or extended register state.

At any physical handoff: quiesce pending work, stop cursor ticks,
save outgoing memory and register state with explicit ownership,
establish incoming mapping/registers/palette, restore contents,
invalidate bank/cache state, grant only on successful verification.
Test failing and nested transitions. Offscreen VRAM and font planes
need explicit policy; do not equate visible bytes to the entire
preserved VGA/SVGA device state.

## Next work order

1. Confirm public Win3.1 VMM/LE DDB and control entry ABI, service
   table IDs/ordinals and licensing provenance. Build a separate
   read-only, non-display VxD smoke test; verify system load/unload
   (boot/shutdown), no hardware I/O/trapping. No VDD replacement.
2. Implement a portable tested video-context model and hardware
   capture/restore interfaces, beginning ET4000AX. Validate with
   simulated banked device and DOS harness rather than changing
   a working Enhanced configuration.
3. Determine essential 3.1 VDD service set (initialization,
   VM lifecycle, focus/PIF/access, system message mode, grabber
   negotiation and PM API). Define service error and lifetime
   contracts before linking an actual replacement. Preserve prior
   VDD/DRV/3GR set and use disposable VM.
4. Once mandatory VMM/Windows interfaces are understood and
   safe, develop own VDD/3GR as matched components; desktop,
   fullscreen DOS, then common virtual text presentation and
   repeated switching. Validate per-VM isolation before broad
   graphics modes, then second chipset and accelerated ownership.

## Public reference sources (interfaces only)

- Microsoft Windows 3.0 DDK Virtual Device Adaptation Guide:
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
- Win3.1 DDK compatibility and multiplex notifications:
  https://dos-help.soulsphere.org/ddag31qh.hlp/ovr_compat.html
  https://dos-help.soulsphere.org/ddag31qh.hlp/winint2fabout.html
- KB Q80901 / Q75008:
  https://www.betaarchive.com/wiki/index.php/Microsoft_KB_Archive/80901
  https://jeffpar.github.io/kbarchive/kb/075/Q75008/
- OS/2 Museum historical investigation (secondary):
  https://www.os2museum.com/wp/windows-3-x-vddvga/
- Open Watcom v2 Linker guide:
  https://open-watcom.github.io/open-watcom-v2-wikidocs/lguide.pdf
- Peter Norton, Writing Windows Device Drivers, chapter 9:
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf

Documentation is reference material for ABI facts. Do not copy
DDK sample implementation or assume a public repository's derivative
code is Apache-compatible. Verify provenance/licenses if borrowing
any implementation; default to independently authored source.
