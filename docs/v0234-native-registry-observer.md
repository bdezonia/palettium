# v0234 — native multi-VM registry observer

## Scope

v0232 PALQ32 and its v0229 PALVMM reporter are the native-proven
control. The corrected report has a qualified lifecycle PASS.
Neither that binary, its protocol, its narrow packer, nor the
installed display driver/VDD/grabber is changed. v0233's actual
C89 observer, registry and owner are now connected to a separate
PALOBS.386 diagnostic and PALOBS.EXE DOS reader. The shared
registry still attaches invalid identity tokens, never publishes
video images, and has a rejecting hardware backend.

The new resident wrapper is the proven PALQUERY instruction
envelope, with different function targets, DDB and 348-byte
zero-initialized observer/query state. Explicit compile-time
checks ensure the flat C calling convention's client frame and
state size. Watcom uses -ei and -zp4 for consistent 32-bit enum
and alignment layout, -zc to place constants in code where possible,
and no default runtime libraries. Only Device_Init requests
the V86 INT 2Fh hook (even if observer initialization was refused,
so the report can expose that refusal). As in PALQ32, a hook
installation failure returns CF set only at Device_Init. Other
observation losses never fail Windows notifications. The observer
does not register a video hook, device ID, service table, PM API,
port/page mappings or access the hardware.

## DOS protocol

Six low words exactly match the new v0234 query (different AX, DX,
SI and DI from the previous helper); DI selects one of seven banks.
Each replies AX=504Fh, BX=0234h, CX=epoch, DX/SI/DI=three unsigned
16-bit fields. Unrecognized requests chain unchanged. Client high
words are preserved; no guest-supplied pointers, buffer access,
VMM file I/O or memory allocation.

| Bank | DX | SI | DI |
|---|---|---|---|
| 0 | Flags | Seen message bitmap low | Seen high |
| 1 | Created | Initialized | Stopped |
| 2 | Destroyed | Normal termination | Registered guests |
| 3 | Current generation low | Current generation high | Native stage |
| 4 | Missed | Refused | Unexpected hardware |
| 5 | Current handle low | Current handle high | Suspends |
| 6 | Last generation low | Last generation high | Resumes |

Flags: 1 initialized system, 2 current initialized and not suspended
guest, 4 no video grant, 8 closing, 16 saturation/overflow. Live count
includes stopped entries awaiting Destroy_VM. Current handle is
obtained from actual callback EBX and resolved in the shared registry,
not supplied by the DOS reader. Generation words are full 32-bit.
Counters are saturated for reporting; overflow refuses a PASS.
Epoch changes on each relevant lifecycle event and any newly seen
control bit; repeated unrelated focus events do not invalidate a
report. It saturates rather than wrapping. The reader collects all
seven banks, retries up to three times on epoch mismatch, and reports
raw returned words even when incomplete. Counts and invariants
must agree, with no missed/refused/hardware events, before it
prints PASS: CURRENT GUEST REGISTRY. That PASS proves the current
guest's observation, not a two-guest or destruction test by itself.

## Bounded multi-page LE compatibility packaging

A separate original tools/pack_win31_observe.py reads the actual
Watcom-linked PALOBRAW.386 and generates PALOBS.386. The v0231/v0232
compatibility packer remains unchanged. No proprietary VxD, ROM,
DDK binary, or downloaded code is used as input.

The actual C89 core+query is now larger than a page; GCC i386
compiler-only sizing gives 4,467 bytes of code/constant data before
the control wrapper and DDB/state. A separate GNU-assembled
wrapper and real GCC ELF link gave 4,523 code bytes, a 64-byte
compiler-generated constant table, 404 bytes DDB/state and 24
absolute internal relocations plus 26 already-linked PC-relative
relocations. Reconstructing a Watcom-shaped LE fixture from the
actual ELF relocation model produced a four-page packed LE and
verified every absolute destination under a nonzero modeled base.
This is **host evidence**, NOT a Watcom link or native Windows test.
The actual Watcom output shape still needs qualification.

The new packer only accepts a bounded link (up to 16 file-backed
pages, 2–4 objects: one resident CODE plus resident writable
DATA / read-only CONST), standard 32-bit internal absolute or
same-code near-relative relocations, and sole ordinal-one DDB.
It validates the exact wrapper shape and two state relocations,
distinct compiler call targets, DDB layout and 348 untouched zero
state bytes. The original linked object order and page-aligned
relative placement are preserved; CONST and DATA may contain
compiler-emitted tables outside the DDB/state. Unexpected references
to DDB/state (other than the two expected wrapper pointers) or
overlapping relocations are rejected. Source lists are expanded;
straddling dwords must have both positive/negative page records.
No imports, aliases, chained or additive fixups, unsupported object
flags, unmapped pages or extra exports are accepted.

The output is one zero-based resident 2045h object following the
native-proven layout, all pages preloaded, sector-aligned file pages,
sole ordinal-one DDB with entry flag 03h, and MZ length covering the
whole file. Relative code calls within the original code remain
unchanged; any described same-code near-relative fixups are resolved
to displacements. Absolute fixups are rebased to the combined object,
regrouped per logical page, and emitted as ordinary offset records.
The emitted file is reparsed to verify every relocation and exact
payload plus verified wrapper. Multi-page loading is not yet native
qualified. Unsupported link layouts fail closed and retain the raw
Watcom output for examination; never install PALOBRAW.386 directly.

Relocation semantics reference: IBM OS/2 LX Object Module Format,
§3.13 (internal records, source lists, cross-page source offsets),
https://www.os2site.com/sw/dev/info/lxomf.pdf . Watcom compiler options:
https://downloads.openwatcom.org/ftp/manuals/current/cguide.pdf .
No reference binary or implementation code incorporated.

## Native test — one Enhanced Windows boot

Apply this incremental patch on top of v0233.

From repository root:

    sh windows/win31/vxd/build-observe.sh
    sh dos/build-vmm-observe.sh

Expected output from first: PASS: PALOBS resident LE, N pages,
N audited 32-bit relocations; Built build/vxd/PALOBS.386.
Second: Built build/dos/PALOBS.EXE. Actual Watcom isn't installed
in the host development environment so native build remains pending.

If build or pack fails, send console output; if the packer rejects,
also send build/vxd/PALOBRAW.386 (our raw original compiled file).
No Windows boot is required on failure. Don't install the raw file,
an earlier build, or any file from an incomplete build.

Use the known-working ET4000AX Enhanced VM; exit Windows and back
up SYSTEM.INI/snapshot the VM. Leave existing display driver,
display=VDDTLI4.386 and 386grabber=V7VGA.3GR etc. unchanged.
Remove all earlier experimental Palettium device= lines (especially
the intentionally startup-stopping PALCOMP/PALMARK, and PALQ32).
Copy build/vxd/PALOBS.386 to C:\WINDOWS\SYSTEM and add only:

    device=C:\WINDOWS\SYSTEM\PALOBS.386

Copy build/dos/PALOBS.EXE to C:\. Boot Enhanced normally.

1. Open DOS prompt A and run C:\PALOBS.EXE C:\OBS1.TXT.
   Leave this prompt running/open.
2. From Program Manager open a **separate DOS prompt B** (not a
   nested COMMAND inside A). Run C:\PALOBS.EXE C:\OBS2.TXT.
   Ideally this has a different generation and at least two
   registered guests. Leave B open.
3. Close A normally with EXIT; switch back to B and run
   C:\PALOBS.EXE C:\OBS3.TXT. If the closed guest remains
   registered, allow the DOS window to finish closing and query
   again from B. Destruction may be delayed by Windows.

Send OBS1.TXT, OBS2.TXT and OBS3.TXT regardless of result;
the report filenames prevent overwriting each other. If convenient
after closing B, open one new DOS prompt, run
C:\PALOBS.EXE C:\OBS4.TXT and send it too (later generation;
if Windows reuses a handle, its generation must differ).
This fourth report is optional; actual handle reuse isn't guaranteed.

Expected evidence across reports: first current generation validated,
second distinct live guest (two registered, creation count advanced),
then stopped/destroyed counts advance while surviving guest B keeps
its generation. No missed/refused/hardware events and no grants.
One PASS is not proof of multiple lifetimes. If Windows startup or
operation fails, revert the INI/snapshot and report what happened.
Close prompts, exit Windows and remove PALOBS entry afterward.
No Standard-mode test, no S3 OEM acceleration, no VESA.

## Next step

Use native multi-VM results to qualify actual control sequences and
the general resident link boundary. Only then introduce real backing
allocation and publication, separate mapping/fencing from physical
video selection, and verify capture/restore with independent VDD
ownership. Keep native DOS VM tests read-only until those policies
are ready.

## Host validation

Full main and standalone C89 host regressions exited zero with
296 PASS lines. Focused query/reader tests include strict signature
and chain behavior, preservation of high words and tail frame fields,
multiple generations, unknown handle, epoch stability and saturation,
count overflow, report filename, missing/partial response, successful
retry and persistent epoch mismatch. ASan/UBSan query run passed.
Five Python pack tests exercise the three-page shape, extra constant
object and nonzero DDB offset, source lists, relative displacement,
both sides of straddling fixups, independent modeled relocation,
input and output rejection, and fake Watcom build/stale output guard.
Compiler-derived ELF relocation experiment is recorded separately
in handoff/evidence/v0234-32bit-pack.txt.
