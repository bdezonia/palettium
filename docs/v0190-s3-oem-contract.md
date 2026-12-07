# v0190 — OEM S3 Enhanced-mode contract and bank preparation

## Native evidence (v0188/v0189)

The exact OEM driver/INI works in Enhanced mode. Changing only the
display driver and [Palettium] section hangs, usually without PALLOG.TXT;
WIN /B has not produced a log either. Earlier VGA-derived INI with the
same OEM VDD/grabber reaches Enable0 and logs successful return, then
hangs; v0189 logs 29 successful memory-destination BitBlts and 45
successful DIB conversions with no recorded screen BitBlt. Both cursor
mailboxes have failed. EMM386 #06 at 00B8:0BB9 is intermittent; that
address has not been attributed to any module. No log in the exact OEM
configuration is not proof that Enable was or was not entered.
Existing Standard and DOS paths are still the validated baselines.

## Binary-interface evidence, specific to the supplied OEM versions

Only interface observations are recorded here. The three supplied
binaries were examined locally; no proprietary implementation, binary
or disassembly is part of this patch. The OEM driver is v1.42b22.
SHA-256:
- S3TRIO.DRV c366476b9add91969dffa804a696496b780d572ea54eb8d9317be849cda81da8
- VDDS3764.386 3ae7fefd57323d2b28e21fc21bb2a92bcd485d1b5eae71790c693de59fc5f5ca
- S3911GRB.3GR e9a6f8b6b1fda771ac9c798ea7b380d3522a36bc6211ee756589da62cdc29fa1

Addresses below are NE segment-relative or LE object-1-relative,
not runtime selectors or flat addresses. The VDD exposes PM API at
object 1:3392, gates to the system VM, and dispatches client AX. The
OEM DRV uses the following lifecycle:
1. Enable style 1 (NE seg 5:0628–0658): INT 2F AX=4000 (in its
   protected-mode setup), AX=1684 BX=000A to find the VDD API
   ES:DI, and AX=1683 to obtain the current VM handle in BX.
2. In mode activation (seg 5:2c81), far call service 0Ah. The
   observed client arguments are EAX=0Ah, EBX=VM handle,
   ECX=pitch*height, DS:SI=resident state, EDX=two offsets in DS
   (high word flags, low word auxiliary status), ES:DI=resident
   far mode-reinitialization callback. This is not a public
   generic S3 interface.
3. Service 0Dh (seg 5:2f2b) after mode setup.
4. It also uses 0Bh/0Ch for an optional framebuffer selector
   route, and 4004h during Disable. The exact notification and
   lifetime semantics remain to be resolved before implementing.

Evidence in the VDD:
- 0Ah at object 1:3415 maps and retains the DS:SI state pointer.
  State+6 is a table of 14 WORD selectors. It separately maps
  both offsets carried in EDX and retains the ES:DI callback.
  It installs a GP-fault hook and computes screen-memory
  reservation/bank information from ECX.
- That state is live, not a copy: object 1:3713 scans the selector
  table and 3774 onward reads/writes state WORDs for the fault
  path. Object 1:572 modifies the flags via the high-word EDX
  pointer. Object 1:122d reads the low-word EDX status pointer.
- Object 1:09d4 and 1f05 load the registered flags pointer and
  dereference it with no null check on those paths. The pointer
  is initially zero. This is concrete evidence that the VDD is
  designed around driver-supplied state, not just a valid entry
  selector. It does NOT establish that either instruction was
  reached on a failing boot, that page zero is unmapped, or that
  this caused EMM386 #06.
- Object 1:455–4c0 checks for the registered callback and uses VMM
  services to invoke it in client context; the OEM callback really
  reinitializes mode, not a no-op success stub.
- 0Bh at 35ea concerns the linear framebuffer selector; 0Ch at
  3689 frees that selector, not the state registration. 0Dh at
  36b5 invokes register capture. Do not assume 0Ch unregisters
  the callback, pinned state or GP hook.
- The VDD tracks CR35[3:0]/CR51[3:2] bank fields (e.g. 34f2,
  3500, 3870, 3878). During mode setup and banked clearing the
  OEM driver uses these legacy registers (seg 5:2cd5 onward).
  Palettium previously used CR6A for every bank after bank zero.

The VDD/DRV interaction is thus a much stronger lead than another
cursor or raster tweak. The stock VGA/ET4000 VDD contract cannot
simply be transposed to this specific OEM VDD.

## Implemented prerequisite

One S3TrioState banking scheme, selected before mode activation.
Standard and DOS retain CR6A. The existing experimental Enhanced
session selects legacy CR35/CR51, keeping CR6A zero. Both routes
share mode setup, bounds, bank cache, scalar/block I/O, renderer
and palette; unrelated CRTC bits are preserved. No new rendering
path, new INI option, VESA call or hardware engine enable.

Before Enhanced PDEVICE publication, read original bytes in all
five visible banks, write distinct tags at one common aperture
offset, read all tags, restore all originals and verify them.
Detect stable aliasing; fail startup and restore BIOS mode if
verification fails. This check is exclusive startup only, not a
test of multitasking, VDD ownership or arbitrary change of mapping.

## Next development step, not a request for another native run

The above banking change is host-validated. It does not repair
the missing private driver registration, notifications or callback.
Do not launch another Enhanced desktop trial on this patch alone.
Do not call undocumented services merely with fabricated state.
Next establish the remaining donor shutdown/ownership semantics
and resident callback ABI, then design the minimal independent
Win16 S3 VDD adapter with real mode restore, exact 32-bit register
preservation and stable lifetime. Keep it Windows-side; no private
VDD contract in the S3 hardware or common renderer. If the OEM
contract cannot be safely met, plan a matched VDD/grabber path
instead. No further user artifacts needed at present, no native
map request, no Standard retest. User supplied a working OEM
control and all three requested binaries.
