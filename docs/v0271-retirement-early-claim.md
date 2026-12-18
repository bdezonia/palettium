# v0271 — reserve the isolated V86 page at the documented early phase

## Actual native evidence from v0270

The user confirmed that EMM386 was disabled and `EMMExclude=D000-D0FF`
was configured before Windows restart. The original report is preserved
as `handoff/evidence/v0270-native-PALRET.TXT`:

    Enhanced detection AX=0A03
    Before AX=5254 BX=0270 state=5 reason=1 retired=0 first_flags_hi=0000 last_flags_hi_low=00 faults=0
    Reservation detail=4 (global claim set) observed=007F prior_D0_PTE=0012B267
    Preassignment global_C0_DF=FFFFFF00 system_C0_DF=FFFFFF00
    Result: REFUSED: DIAGNOSTIC NOT READY

At Device_Init all seven observations succeeded. Bitmap word 6 covers
pages C0–DF; its D0 bit (00010000h) is set in BOTH the global and system
VM claims. The PTE is present, writable, user-accessible and points at
frame 0012B000h, not physical D0000h. The page was not ours. We cannot
determine the identity of its claimant from these bits. PALRET correctly
refused without any assignment, hook, guest map, fault or retirement.
The exclusion did not constitute a VMM reservation. Do not override it.

## Documented phase split

The earlier v0269 implementation required a system VM/current low
alias at Sys_Critical_Init; v0270 corrected that context assumption
but also deferred the global reservation, which is a separate action.
Hazzah, _Writing Windows VxDs and Device Drivers_, 2nd ed., p. 49
(https://ftpmirror.your.org/pub/misc/bitsavers/pdf/microsoft/windows_95/Hazzah_-_Writing_Windows_VxDs_and_Device_Drivers_2ed_1997.pdf#page=64),
explicitly recommends reserving V86 device pages at Sys_Critical_Init.
For Win3.1-era service semantics, Thielen, _Writing Windows Virtual
Device Drivers_ (1994), p. 36
(https://bitsavers.trailing-edge.com/pdf/microsoft/windows_3.1/Thielen_-_Writing_Windows_Virtual_Device_Drivers_1994.pdf#page=55)
distinguishes global assignment of unassigned pages from per-VM
assignment, which needs a VM. Norton et al., _Writing Windows Device
Drivers_ (1992), pp. 117–119 and 307–308 (links in v0270 doc), describes
the system VM lifecycle and global/per-VM bitmap semantics.

v0271 implements the two independent prerequisites at the appropriate
phases, without assuming a system VM in the first phase:

* At Sys_Critical_Init, query only the global bitmap (hVM=0); proceed
  only if the fixed D0 bit is clear. Request the documented global
  assignment and immediately verify that the bit became set. If already
  claimed or query fails, do not assign. A clean service refusal is
  reportable only after a fresh global query proves the bit remains clear.
  A partial/indeterminate assignment or missing successful readback
  fails diagnostic initialization.
* At Device_Init, confirm the checked system VM handle and current VM;
  observe both global/system claim words and the current low D0 PTE.
  A successful early assignment plus fresh set bits in both bitmaps is
  required before installing the fault hook. A later claimed bit alone
  is never evidence that PALRET owns the page. Do not perform a new
  assignment here. A missing proof after successful acquisition or
  failed hook fails diagnostic initialization.
* The later system PTE is read-only evidence, not the source of access
  authority. It may point to backing memory after early reservation.
  The probe never maps or reads/writes that system D0 page. The old
  pre-assignment PTE eligibility test cannot be used as a postassignment
  ownership test; the documented global acquisition and readback are
  now the prerequisite. No other physical region or free-page search.
* At VM_Init, and freshly again during ARM after proving exact current
  guest/frame and instruction code, require the D0 claim in that guest.
  Only then map our separately allocated ring-0 page into that guest,
  verify both aliases, and close them with the existing VMM operations.
  Failed guest claim does not map or close the page. Existing terminal
  refusal, fallback on owned RAM only, and verified stopped-VM
  revocation/deallocation remain unchanged.

Early free/readback-on-refusal buffers are poisoned with set bits;
readbacks requiring a claimed bit start with zero. Unwritten query
buffers cannot authorize a claim. Duplicate critical-init is refused.
No change to DDB init order, candidate address, assembly service
encodings, shared decoder or production selected-VDD code.

## Report changes

Version 0271. The DOS report adds a third read-only observation:

    Reservation detail=<n> (...) observed=<hex> system_D0_PTE=<hex>
    Device_Init global_C0_DF=<hex> system_C0_DF=<hex>
    Critical_Init pre_C0_DF=<hex> post_C0_DF=<hex>

Interpret only observations with the appropriate bit set:
0001/0002/0004/0008 critical/device/checked handle/current,
0010/0020/0040 late global/system/PTE, 0080 successful assignment,
0100 verified set-bit early readback, 0200 installed hook, 0400
early query copied, 0800 early postassignment query copied, 1000
guest claim proven. Late/guest missing proof cannot be covered by
the corresponding historical observations. Normal READY mask 1FFF.
Code 4 now refers to the EARLY global claim, code 10 to clean early
refusal; new codes 11 missing early reservation, 12 lost late global
claim, 13 lost late system claim, 14 guest claim not proven. Codes
6, 8, 9 are historical preassignment checks (not emitted by v0271).
Other existing code numbers retained. User may see no reply if
diagnostic initialization fails after partial acquisition; restore
snapshot and report the boot behavior.

## Native test and roadmap

Apply v0271 over v0270, rebuild both components and copy both fresh
binaries (BX=0271). Use the existing v0269 disposable Enhanced mode
procedure: same verified-unused fixed page, no upper-memory manager,
same exclusion, no other probe. Run one fresh DOS box and PALRET.EXE
once; send complete PALRET.TXT. If initialization fails, stop and
restore snapshot; do not force initialization. No additional config
changes or Standard-mode test.

If early global bit is already claimed, this route is unavailable
under the tested VMM configuration. Do not keep changing pages or
initialization order blindly. Reassess a documented isolated access
completion route, independent of card type. On actual qualification,
resume shared native frame/fetch/completion and live owner byte/latch/
scratch mediation. Separately audit the selected-VDD initialization
phase contract; this probe does not qualify production VDD or resource
registration. No Tseng-specific code.
