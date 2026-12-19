# v0284 — cursor metadata admission before physical ownership

## Native evidence

The v0283 Watcom trace build and pack ran on the user's 86Box
ET4000AX Windows 3.1 lab VM. After the failed Windows launch the
status bar was **63:03 gggggggG-rrrrrrRr**. This proves the actual
selected VDD was executing and ordinal 03h reached the public
ring-0 bridge and was refused. Most recent VMM control: 01h
(Device_Init); freeze 02h (terminal refusal). The trace does not
distinguish admission failure versus scope/ingress failure or
prove Device_Init completed. It does not yet qualify Sys_VM_Init,
any physical owner, a desktop, or a real shutdown.

## Contract and correction

Microsoft Windows 3.0 DDK Virtual Device Adaptation Guide, chapter 35,
documents VDD_Hide_Cursor and VDD_Set_HCurTrk:
https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
The existing Win3.1 service table identifies them as 03h and 06h.
Hide_Cursor sets or clears the windowed-cursor preference based
on EAX; Set_HCurTrk sets a caret tracking preference. Both accept
the VM in EBX and return no result. Neither is a physical video
operation. The old blanket runtime_live predicate incorrectly
requires completed Sys_VM_Init even for these metadata updates.

The shared public-service policy now admits exactly those two
metadata services between completed Device_Init and Sys_VM_Init
(HOOKED or CHECKED), after native registration, while the first
system lifetime is creating and bootstrap-eligible, with a
quiescent bus and untouched uninitialized map. Current VM and
registered system identity must match the creating entry.
Existing platform scope, ingress serialization, and failure/busy
checks still apply. No temporary fake physical grant, no implicit
map publication, no port/VRAM/BDA access, no guest admission, no
new dependent provider or fabricated success. The real stored
preferences persist into the live system. The regular live path
and all other service gates (including Query_Access denial)
remain unchanged. The cursor changes are board-independent.

Trace distinguishes further terminal public service refusal:
- 66:xx: native ingress rejected (null frame or nested ingress).
- 67:xx: missing/busy context, unsupported service admission, or
  failed platform-scope predicate.
- 68:xx: execution rejected (lifetime/phase/provider/operation).
- 63:xx: remaining bridge refusal, including failed ingress leave.
xx is the service ordinal, not a chipset status. All preserve the
existing first-terminal freeze mechanism.

## Verification

Selected native public entry regression for base VGA and ET4000AX:
before-registration denial; set/clear and track after Device_Init;
reject wrong VM, foreign roster/current VM, VMM reentry, stale
generation, busy control/page/switch, nested ingress and early
Set_VMType; deny Query_Access; accept after Init_Complete. Exact
frame preservation for no-output services; no port/aperture access,
route publication, allocation, BDA writes or physical grant from
these metadata requests. Successful system bootstrap preserves
the flags; normal live clear and post-exit refusal. Existing
owner I/O/page, lifecycle, firmware restore and chipset boundary
regressions remain. Native graph and bridge/LE packer regressions
run independently. Actual Watcom and Windows validation pending.

## Next real test

Apply over v0283, use the same disposable VM and stock VGA display
and grabber, same selected [386Enh] display=PALVDBG.386 and ISABugger
configuration. Build and pack with the normal Watcom tools:

    python3 tools/build_win31_vdd_raw.py --board et4k --system-only-lab --trace-isabugger
    python3 tools/pack_win31_vdd.py --board et4k --system-only-lab --trace-isabugger

Copy the freshly packed build/vdd-raw/et4k/PALVDBG.386 into
C:\WINDOWS\SYSTEM, cold boot, and run WIN /3 /B. Do not install
PALVRAW.386. Report success or exact full status bar before reset.
No new memory reservation, separate debug probe or further INI
changes. On recurrence of 66:03 / 67:03 / 68:03 resolve the
specific refusal instead of bypassing scope or ownership. On
progress to a different stage, use the real trace rather than
guessing which required VMM/PM contract comes next.
