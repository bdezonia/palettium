# v0238 — real backing bound to VM lifetimes, still no video ownership

## Native v0237 acceptance

User PALMEM.TXT is preserved verbatim in
handoff/evidence/v0237-native-PALMEM.TXT. Actual Windows 3.1 response:
5/5 banks, status 2, checks 000F, runs 1, acquired/freed 2/2,
pending 0, VMM observed 64/256 pages, 1,310,720 verified bytes,
error 0, PASS. Thus the original Win3.1 page-allocation/size/free
shim, actual Open Watcom/LE packaging, PG_SYS fixed zeroed provider
and independent full-byte backing are native qualified for this
specific test. No need to repeat PALMEM.

## Next boundary

Reuse actual chipset-independent PAL_VgaVmStorage, RG_VideoVmRegistry
and RG_VideoStoreAllocator. pal_vm_backing composes those records with
Win386 native lifecycle notifications and one page block per image.
The controller owns an idle logical owner and a registry, caller owns
stable records and the board binding/extra image. Pool size is supplied
by the caller, not a shared graphics/VM limit. Each image has its own
metadata, exact capacity and actual page lease; slot.storage points to
the image. Native system init is NOT video readiness. No publication,
guest dispatch, maps or hardware grants are permitted through this
pre-ownership controller. It refuses to stop a published/bound context;
future real ownership must use the existing RG_VideoMap fencing path.
Do not treat the controller as a complete VDD.

Separate publication translation unit from allocation/retirement, so
the native lifecycle probe links no snapshot publication or register/
VRAM replay code. Shared validation semantics preserved; no libc
needed by the storage lifetime code. Same v0237 native service assembly.
pal_vm_events.h shares observed message/stage vocabulary without
changing PALOBS behavior. Old PALMEM and PALOBS profiles remain intact.

| Native message | Storage action |
|---|---|
| Device_Init | remember verified system handle; install query |
| Init_Complete | allocate and attach system's invalid backing |
| Sys_VM_Init | set native system stage only |
| Create_VM | allocate and attach guest's invalid backing |
| VM_Critical_Init / VM_Init | track observed native stage |
| VM_Suspend / VM_Resume | scheduling hint only, including early/late notices |
| VM_Terminate | mark terminating; retain lease |
| VM_Not_Executable | stop registry entry; retain lease |
| Destroy_VM | stop fallback, detach exact generation then release |
| System_Exit | retry old detached leases, retire guests before system |
| Sys_Critical_Exit | no allocation, free or other memory services |

The Win3.1-era Create_VM contract permits allocation of resources for
the emerging VM; no guest code is executed here. See Norton, Writing
Windows Device Drivers (1992), ch.6 p.119/scan p.130:
https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
and Microsoft Win3.0 DDK, Virtual Device Adaptation Guide, control
messages: https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
The new actual allocation/free points during guest lifecycle have NOT
yet been native tested; v0237 proved calls at Init_Complete only.
No memory manager services at critical exit, scheduling or V86 query.
No allocation or release at critical initialization/stop.

Failed allocation never registers an image. Detached release-pending
record cannot be reused until retry succeeds; later VM with same
native handle may use different available record with new generation.
Retirement retry acts on original lease object, never reused handle.
Counters count attached leases and quarantined rollbacks (a successful
rollback before attach is not counted as a net lease). All failure
results are diagnostic in PALBACK, not refusal of a DOS VM. Duplicate
returned live handles violate the independent provider contract:
fail closed, refuse additional allocation and ambiguous free. Host
tests deliberately model this; actual VMM is expected to guarantee
unique live handles. Native marker writes only after VMM size/address
matches and ranges independent. No arbitrary client pointer input.

## PALBACK diagnostic

Opt-in PALBACK.386 with three caller-supplied slots (system + two
simultaneous DOS guests). Base VGA 256KiB **capacity only**, not active
physical VGA binding. Its port/aperture callbacks reject and count every
attempt, and no snapshot is published. Works with the installed
graphics board unchanged; not a chipset test. 768KiB peak locked
backing + resident metadata. Host tests also exercise four separate
1MiB contexts and independent extension state with identical controller.

At each attach independently query VMM page count/address; require
64 pages and distinct handles/nonoverlapping page ranges. Check
fresh zero and write generation-dependent 4-byte tags at offset 0,
65534 (crosses 64KiB), and final four bytes. Verify all current
generation tags before and after destruction, after create/init,
and by read-only report. Full-byte storage independently passed
v0237; this test specifically detects wrong identity, cross-VM
contamination and premature/reused retirement. No address content
from any actual guest, no VRAM data or fake saved image. Read-only
V86 query reports coherent counters across eight banks. No pointers,
memory commands or page service calls from query. No native API export.
Packing uses proven observer wrapper, 3544-byte zero-initialized state
and v0237 exact shim audit with new fixed PALBKRAW/PALBACK profile.

## Single native test

Apply the incremental v0238 patch over v0237. From repository root:

    sh windows/win31/vxd/build-backprobe.sh
    sh dos/build-vmm-backprobe.sh

Outputs build/vxd/PALBACK.386 and build/dos/PALBACK.EXE. If packing
rejects actual Watcom link, retain build/vxd/PALBKRAW.386. Shut down
Windows, take a disposable VM snapshot, copy newly built PALBACK.386
to C:\WINDOWS\SYSTEM, preserve SYSTEM.INI, replace the experimental
PALMEM.386 line (or PALOBS.386 if restored) under [386Enh] with:

    device=PALBACK.386

Only this experimental PAL*.386 line. Leave the normal display driver,
VDD and grabber exactly as before. Use one Enhanced boot, no new
Standard mode or hardware chipset runs. Prefer at least 16MiB RAM.

1. Open DOS prompt A and a second independent DOS prompt B (not
   a second COMMAND.COM nested in A). No other DOS VMs.
2. Close A normally using EXIT, leaving B open.
3. In B run the newly built PALBACK.EXE:

       PALBACK C:\BACK1.TXT

Send BACK1.TXT regardless of result. Expect coherent banks 8/8,
flags 000F, tagged 3, peak live 3, two guest creates and inits,
one destroyed, acquired 3 / freed 1 / pending 0, attached 2,
stopped/normal terminations 1, current gen 3 stage 3, zero errors
and hardware attempts, and PASS: NATIVE VM BACKING LIFETIMES.
Native evidence of system/remaining guest final shutdown release
is not available from a live report. Host tests verify exit cleanup;
v0237 proved real PageFree. Do not request a second test solely for
shutdown evidence. Remove PALBACK device line after test or restore
snapshot if Windows fails. A failure to boot is not evidence of
driver hardware failure; preserve raw build if pack rejected.
If report is wrong version or absent, first verify copied files.

Next: native guest allocation/retirement confirmation and initial
snapshot construction policy. No actual system capture against
active OEM VDD, no destructive hardware ownership or VESA,
no restart of S3 OEM acceleration debugging.

## Host validation

Focused host tests use actual independently allocated memory behind
the proven service seam, complete native-control-style lifetimes,
known early/late scheduling, retirement and survivor tag verification,
handle reuse, allocation/refusal/rollback failures and critical-exit
non-service guarantee. Four extended contexts use same controller.
DOS reader mock refuses one guest, release pending and incoherent
epoch. LE test checks profile, state length and native service byte
audit. Compiler-only 32-bit layout check and ASan/UBSan (LSan disabled
under ptrace). Actual Open Watcom tools not available here; actual
v0238 Watcom build and native Windows run pending.

Full host test-all exit 0, 319 PASS entries; focused evidence
and full logs in handoff/evidence/v0238-host-focus.log and
handoff/evidence/v0238-host-test-all.log. Preserved PALMEM report
is exact native evidence for v0237 only.
