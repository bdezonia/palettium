# v0240 — master build and compile validation

## Why

The existing host-wide `make -f makefiles/Makefile test-all`
compiles and runs C89 host tests, including the shared VDD architecture.
It cannot tell us whether v0239 image seeding and other currently
unlinked code compile correctly in the Open Watcom segmented and
flat models. The checked-in native recipes are effective but scattered.
Keep them as the canonical flags/linker/audit paths and introduce one
master coordinator, not a second implementation of every native build.

## Commands (repository root)

    make test-all     # Linux compilation + all host tests
    make native-all   # Open Watcom build/compilation only
    make check-all    # host test-all, then native-all
    make native-list  # no tools invoked; print full native plan

The old `make -f makefiles/Makefile` entry still works with all targets.
The root Makefile includes it; no duplicated recipes. Normal `make`
continues to mean the original basic host `all` target. To start from
scratch, run `make clean` first as a separate invocation; do not race
clean and build under parallel make. `check-all` is sequential even
when passed -j. If host tests fail, it does not start the native phase.

Set up your usual Open Watcom environment (including WATCOM, PATH and
compiler include/library configuration) before the native targets.
Preflight checks that WATCOM is set and that wcc, wcc386, wcl, wlink,
wasm, wrc, wdump, sh and python3 are available; it checks the planned
source/recipe paths and output identities before touching existing
outputs. It does not install Watcom or search for donor resources.

## Matrix

35 real build-recipe jobs cover:

* Both complete original-resource display drivers (PET4K31.DRV and
  PS3T6431.DRV), invoking exactly the existing combined build and
  resource/link audit scripts with no donor path.
* All retained Win16 control/ABI/diagnostic recipes, including
  historical staging and Enhanced-mode experiment drivers. The old
  windows/win31/Makefile smoke DLL is covered by build-win16.sh.
  Retaining these build controls is not an instruction to install
  them. The historical raw staging/experiment DRVs are not newly
  bound with resources or promoted to installable products.
* All eight DOS diagnostic/reader releases.
* All existing Win386 VxD probe recipes including the two compatibility
  wrappers (each wrapper builds the underlying diagnostic before
  packaging the compatible one, so do not duplicate that invocation).

99 additional translation-unit jobs at this revision:

* All 42 C files under common/ and hardware/ in BOTH 16-bit large
  model and flat 32-bit modes. This covers v0239 seed construction,
  the generic map/registry/owner and VGA/ET4K guest dispatch, even
  where no corresponding native executable currently links them.
  Shared-source discovery is deterministic, includes new C files
  automatically, and covers the simulator too.
* Two staged Win16 modules not otherwise linked by a native recipe.
* All thirteen Win386 adapter/probe C files in the 32-bit model
  (including scalar I/O and exact page dispatch units not linked by
  the probe). Flat-only page allocator intentionally not built as a
  16-bit module. The compile flags mirror the maintained 32-bit ABI
  choices used for the most recent VxD probes.

A compile-only object is **not** a native executable, resident code
audit, runtime or VDD. No fake link stubs are used. Separate directories
under build/native-check/16 and build/native-check/32 retain the
complete source-relative name, avoiding duplicate basename collisions
and overwriting the real linker objects. No Windows 3.11/95/98
native executables asserted; those adapters are still future work.

Build jobs execute serially because several recipes reuse linker
objects, resource staging files and diagnostic output paths. Master
uses fresh default variant choices; inherited PAL_* build-selector
flags cannot accidentally compile the wrong requested driver. Other
Watcom environment settings remain intact. The master removes only
each recipe's named final output(s) before the job and again on error;
zero exit without a nonempty new artifact is a failure. Raw failed
VxD packer output remains available for diagnosis. Independent jobs
continue so one old diagnostic failure does not hide every subsequent
compiler error. Aggregate status is nonzero if anything failed.
Warnings appear in the complete log and are not blanket-converted to
errors: preserve the existing compiler/linker policies.

## Local artifacts and native validation

The normal outputs stay where the individual recipes already write
them (tests/exes, build/dos, build/vxd or the old Win16 probe
directory). All compile-only objects and a single freshly generated
build/native-check/NATIVE.LOG are under the generated build tree.
The log contains commands, output, failures, and totals. The console
shows progress and the tail of any failed job. When reporting errors,
send NATIVE.LOG (not all linker maps unless requested). The log only
changes after preflight succeeds; a missing tool reports a failure
without modifying previous build outputs or log.

There is no VM launch, installation, SYSTEM.INI modification, or
hardware access. Do not install all historical/experimental .DRV or
.386 files; the native build is a compiler/linker validation only.
No OEM VDD or donor build dependency reintroduced. S3 native compile
coverage is a build regression, not a new hardware acceleration
experiment. Complete native driver scripts still perform their
existing original-resource/import/residency audits.

## Tests and limitations

Host tests verify coverage of every current native recipe (including
nested wrapper scripts); all shared and VxD C translation units;
every Win16/DOS native C file; distinct output paths; default build
selectors; full orchestrated plan with deliberately fake tools and
recipes; per-job failure continuation, stale/empty output rejection,
and aggregate status; both make entry points and sequencing. This
is explicitly an orchestration test, not Open Watcom compiler output.
The actual Watcom tools are not available in this development
workspace. The first real `make native-all` remains to be run on
the user's configured Linux Watcom environment. It may reveal
compiler or link errors in older controls or new compile-only code;
fix the actual evidence instead of ignoring those jobs.

No change to v0239 runtime or seed architecture; next after this
build checkpoint is the authoritative system-video bootstrap and
appropriate new-DOS-VM initial video state policy, with no OEM S3
acceleration work and no VESA.

Clean host regression: 325 PASS entries, exit 0. The final focused
mock suite was rerun successfully after adding the new-recipe
preflight inventory guard. Evidence logs are in handoff/evidence.
