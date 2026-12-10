# v0228 — observable native VM lifecycle diagnostic

## v0227 native evidence

The maintainer built both PALPROBE.386 and PALSYSVM.386 using Open
Watcom and both binary audits passed. The active SYSTEM.INI and file
placement were verified: changing the configured name to a nonexistent
file prevented startup. With PALSYSVM configured normally, Windows
started and PET4K31.DRV/USER/Program Manager loaded successfully.
Original BOOTLOG and build output are in handoff/evidence/v0227-*.
BOOTLOG lacks even the standard VxDs; it cannot independently prove a
control callback ran. The positive loader evidence is accepted; do not
repeat the original file-name test or rebuild the display driver.

## New opt-in probe

PALLIFE.386 is separate from PALPROBE and PALSYSVM, which are not changed.
It uses a tiny initialized resident C89 record (four native DWORDs).
It observes only control notifications and opaque handle equality.
There is no video hardware access, port/page hook, mapping, private
device ID, allocation, API export or service table. It is not a VDD.

| Message | Value | Evidence |
|---|---:|---|
| Device_Init | 1 | Incoming nonzero EBX matches Get_Sys_VM_Handle |
| Init_Complete | 2 | Startup initialization complete |
| Sys_VM_Init | 3 | Matches the same system VM |
| Create_VM | 7 | First eligible non-system VM tracked |
| VM_Critical_Init | 8 | Same VM, after creation |
| VM_Init | 9 | Same VM, after critical initialization |

The native wrapper preserves the incoming control message and VM handle
across the public Get_Sys_VM_Handle service (only called at Device_Init).
It passes a resident state pointer, notification and opaque DWORDs to
a C89 cdecl function. No VM handle is dereferenced. The C function
does not call VMM or touch hardware. Failure at Device_Init returns CF
set; later unexpected notifications do not block Windows or guests.
Candidate destruction/termination clears the candidate; system
termination and consumed positive report permanently silence it.
A wrong handle, partial or out-of-order initial sequence cannot report
success. It intentionally tracks only one candidate; it is a diagnostic,
not the shared production video VM registry or a general verifier.

The single positive VM_Init event calls public SHELL_Message
(device 0017h service 0004h) with the original guest handle, MB_OK
(EAX=0), resident NUL-terminated text (ECX), default caption (EDI=0),
no callback (ESI=0) or reference data (EDX=0). The text is inline
resident code data, addressed by a local call/pop idiom in the flat
32-bit address model. No system-modal fallback, retry, queued Palettium
callback, DOS errorlevel change or private device ID. The message
request is made once, consumed before crossing the service boundary.
If SHELL refuses the message, the probe remains silent and lets
Windows continue. A missing message is inconclusive (not evidence
of a working callback sequence or proof of a VxD failure).

The new LE audit checks the named DDB, zero-initialized state
immediately after it, residency of all nonempty objects, DDB control
pointer relocation, and exact control wrapper shape (branches, two
public service sites, stack cleanup, argument order, message bytes,
local text address, restore and return). The state address and C
call relocation operands themselves are not verified, nor is the
compiled C body; native qualification is required. No assumption
of the full VMM control ABI beyond documented parameters is claimed.

## Native test (one Enhanced VM)

From repository root:

    sh windows/win31/vxd/build-lifeprobe.sh

Expected: PASS audit, build/vxd/PALLIFE.386. If compile/link/audit
fails, send output and do not install a stale artifact.

Snapshot the existing working ET4000AX VM. Exit Windows and remove
the previous PALPROBE/PALSYSVM device= line if present. Copy only
PALLIFE.386 to C:\WINDOWS\SYSTEM. Add to existing [386Enh]:

    device=C:\WINDOWS\SYSTEM\PALLIFE.386

Start Windows Enhanced normally. Open a fresh DOS prompt. Expected
message (normally appears when Windows processes the queued request):

    PALLIFE v0228: system and DOS VM lifecycle PASS

Dismiss it, close the DOS prompt and exit Windows normally. Tell us
whether the message appeared and whether normal exit succeeded (no
BOOTLOG required unless startup failed). If no message appears, report
that instead; do not assume lifecycle pass. Restore original SYSTEM.INI.
This is the only requested native test. Existing display, VDD and
grabber untouched; no Standard-mode test or resource regression.

## Interface facts

Public sources, not copied code:

- Norton, Writing Windows Device Drivers (1992), ch. 7 VM initialization
  and Appendix F SHELL_Message (pp. 357–358):
  https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
- MS Windows 3.0 DDK Virtual Device Adaptation Guide, ch. 34
  SHELL_Message (cross-check; no claim all Win3.0 services translate):
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
- RBIL SHELL service ordinal and encoding:
  https://fd.lod.bz/rbil/interrup/windows/20_vx0017.html
- Later Win9x VMM numeric control-message cross-check:
  https://github.com/JHRobotics/vmdisp9x/blob/main/vmm.h

Do not modify the existing VDD or install actual video callbacks until
cleanup, real trap fences, and native mapping fault response are defined.
