# v0243 — establishing the first authoritative system video image

## Baseline

The user's v0241 native master log had 133 of 134 jobs pass. The
remaining original Win16 PALPROBE.DLL startup/link was repaired in
v0242 and the user reported that it is working. This closes the
known isolated build failure; it is not a new single 134/134 master
log. No driver installation or SYSTEM.INI change is needed.

v0239 could clone a complete private image after qualifying a
template, but could not establish the first system image when the
hardware's hidden access state was not already tracked. Ordinary
capture deliberately refuses unknown AC/DAC phases or unknown
scratch bytes, and must continue doing so.

## Explicit one-time initialization boundary

Only an independently authorized video owner can use this path.
Platform prerequisites:

* Exact initial system VM identity, no guest VMs created yet,
  owner idle and no prior publication; the first generation only.
* Actual exclusive ownership of the selected, previously qualified
  device and its video memory; all VM execution and video producers
  stopped and drained. No competing OEM or stock VDD may own it.
* A proven startup boundary permitting normalization of the old
  hidden AC/DAC transactions and latches. Not a live Windows
  desktop capture or a way to bypass unknown state on DOS return.
* Independently allocated private backing with established exact
  capacity and board-specific access eligibility. No BIOS/VESA
  dependency, guessed offscreen location, mode setting, clock or
  extension configuration change.

The reusable C89 coordinator is an alternative to map initialization:

    zero-initialized map + sole creating system VM
        -> authorize (pure policy check; no fence or port I/O)
        -> fence all guest routes
        -> initial complete capture (no owner grant)
        -> publish first image and mark system runnable
        -> ordinary verified restore
        -> arm coherent trapped routes
        -> map ready, exact system VM physically eligible

Scheduling remains the platform's responsibility. Neither callback
nor the shared operation resumes clients. During all callbacks
the public map gates are closed. Invalid initial state is rejected
before callbacks; authority refusal leaves the map uninitialized
without changing routes. Faults after authorization are quarantined
and require explicit verified recovery under the same exclusive
authority, with no implicit physical grant. A failed initial capture
does not supply a retryable saved image. No automatic retry or
fallback to OEM sharing.

## VGA/ET4000AX initial capture

The startup operation reads the actual supported register inventory
and committed palette. It blanks scanout, captures the existing
adapter-specific inventory and reads **all** physical planes into
private backing, using the existing memory-only planar algorithm.
It then performs an independent second read-only pass over all VRAM,
using a comparison-only store wrapper (no backing writes on the
second pass) to compare against the complete backing before restore
can write the aperture. This detects silent backing alias/corruption
observable by the comparison; it does not establish the physical
capacity or prove an unqualified board's mapping.

The caller chooses a checked per-plane address (not necessarily
unused). The four actual bytes in the verified image at that row
become the *target* latches. This is not a measurement of the
pre-initialization latches, and no old scratch bytes are guessed.
Old hidden state is deliberately discarded at the authorized
boundary. Register capture establishes the normalized AC index
phase and DAC write index zero/component zero. Pending transactions
must not matter at this boundary; already committed palette values
are retained according to the qualified hardware behavior.

Capture does not write the hardware aperture, including scratch.
It can change mapping/index registers temporarily and remains
blanked on successful capture. The ordinary restore verifies
register/extension replay, full VRAM replay, selected target
latches, hidden access state, and original blank bit before granting.
As with ordinary restoration, final scratch repair is write-only
because another read would disturb the established latch state.

The ordinary exact capture/switch API, storage layout and native
lifetime probes are unchanged. The startup entry point is isolated in
a separate C89 translation unit so lifetime-only native diagnostics
need not link the new operation. VGA and ET4000AX share the same
policy and capture algorithm; extension callbacks already supply
the banked implementation. Future chipsets must qualify their
own mapping and extra-state contracts. No S3 OEM debugging.

## Next architectural boundary

This revision is host-model code, not a Win386 VDD takeover.
The authorization callback is a platform contract, not independent
proof that Windows has surrendered the VGA. The Win3.1 adapter
must establish a defensible device-initialization order, serialized
VM scheduling, actual port/aperture trap ownership and stop/fault
behavior before invoking it. Keep the existing PALBACK/PALMARK
etc. diagnostics non-owning. The separate question of a clean
initial DOS guest video image needs BIOS-compatible initialization
policy or a qualified immutable startup template; never clone an
arbitrary Windows desktop into a DOS guest. Preserve shared C89
owner/registry/backing layers for later Windows 95/98 adapters.

No additional native run is requested for this host-stage patch.
Accumulate native compilation and VM checks at a meaningful
integration boundary. The new code is not yet Watcom-compiled or
qualified on real hardware/emulation.

## Validation

* Root `make test-all`: exit 0, 329 PASS entries (negative
  fixture diagnostics are intentionally present in the log).
* Focused strict C89 mapping and full register/VRAM model suites:
  pass, also with AddressSanitizer/UndefinedBehaviorSanitizer
  (LeakSanitizer disabled after its unsupported ptrace startup).
* `make native-list`: 136 planned jobs, including both 16-bit and
  32-bit compilation of the new C89 source. Plan only; no native
  compiler invocation or Windows runtime test.
