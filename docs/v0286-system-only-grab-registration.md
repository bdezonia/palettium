# v0286 — register the resident system-only grab endpoint

## Actual native evidence

v0285 ET4000AX boot progressed farther, changed video modes, then
returned to DOS with black screens throughout, without a message or
fresh BOOTLOG. The complete trace was **68:02 ggggggGG-rrrrrrRr**.
Green 03h is Sys_VM_Init, red 02h is the first terminal refusal.
68h is public service execution refusal after accepted ingress/scope,
02h is VDD_Get_GrabRtn. Unlike v0284, the previous mode-12h BDA gate
did not stop this boot. The system-only config did not supply a grab
routine, although an additional live-runtime gate could produce the
same 68h detail. Do not infer a visible desktop, full driver behavior,
or verified normal handback from this trace.

## Contract and implementation boundary

Microsoft Windows 3.0 DDK Virtual Device Adaptation Guide, chapter 18:
https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/

For the actual callback ABI, the public DDK-derived reference
VDDSVC.ASM (VDD_Get_GrabRtn and VDD_Grab):
https://github.com/PluMGMK/vbesvga.drv/blob/master/VDDVBE/VDDSVC.ASM

The registration service has no inputs and returns a callable near
address in ESI. It does not itself perform a screen grab. The Shell
later invokes that callback with VM handle in EBX, no result, and
permission to clobber registers. An unsupported grab may return
without producing a capture or scheduling an event. These interface
facts are used; no reference implementation is incorporated.

The lab deliberately vetoes DOS VM creation and has no VMDA capture
consumer or matched DOS grabber. It therefore supports registration,
not capture. All grab requests are unsupported within this profile.
The registered permanent near entry is an exact no-effect return,
preserving registers and flags, dereferencing no VM handle even if
called with stale/foreign data, allocating no memory, transferring no
video state, and scheduling no event. It neither reports a successful
grab nor gives permission for raw access. Both selected boards use
the identical entry. No extra hardware mode table or chipset logic.

The registration's platform scope proves actual sole system VM and
exact lifetime, independently of input EBX; the shared service
retains the live-runtime gate. General session still requires a real
grab provider; its endpoint must implement actual qualified capture.
The address is obtained from a dedicated assembly cdecl getter and
supplied explicitly to the system-only platform. A zero or oversized
address is refused. The packing audit verifies permanent code
location, callback bytes, getter bytes and exact internal pointer
relocation. The existing raw packed LE audit carries that fixup to
its final resident object. No new services or device IDs.

Trace refinement: 69:nn = public service live-runtime/startup gate
refusal; 68:nn = admitted execution/provider refusal after that gate
(except version). 67 and 66 retain scope/ingress meanings. Thus a
remaining 69:02 isolates the earlier shared runtime gate from the
missing-provider case. Ordinary builds still have no trace I/O.
Ordinal 0Dh remains explicitly terminal, not implemented.

## Regression and next test

Both selected boards, text and graphics entry: before boot, wrong
roster/current/reentry, busy control/page/switch, mismatched lifetime
and after teardown refuse registration. Live lookup accepts arbitrary
EBX and changes only ESI. No port/aperture/BDA/lease/capture effects.
Independent GAS verifies exact callback return, address getter
and relocation; packed-LE structural fixtures check relocated
address at nonzero load base and reject mutated callback/address.
GNU 32-bit native graph tests verify both selected boards and
trace/nontrace profiles. Actual Watcom link and native callback
registration remain untested here.

Apply over v0285. Rebuild and pack with --board et4k
--system-only-lab --trace-isabugger. Replace fresh PALVDBG.386.
Same stock VGA display/grabber, sole [386Enh] display=PALVDBG.386,
cold boot WIN /3 /B (keep logo). Report full status bar on failure.
If desktop appears, exit normally once; no DOS applications or grab
hotkey tests. Real DOS capture/VMDA, PM/display integration, and
normal DOS handback still require qualification. No UMB/probe.
