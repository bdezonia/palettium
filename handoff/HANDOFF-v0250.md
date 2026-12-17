# v0250 — producer admission and native V86 aperture fence

Continue v0249, retain accepted prior native results. Original
compile-only source and portable C89 producer gate. No display
driver changes, no VESA, no OEM S3 work.

- RG_VideoProducer: bound to exact system generation, one
  whole-operation token, nonblocking admission/drain and fault.
  Logical policy only; the real PM DRV is not yet participating.
- palvfence.asm: current handle, VMM reentry, circular successor,
  nonblocking critical observation, fixed hooked VGA page closure
  and PTE readback, local trap request. No scheduler mutation.
- pal_vdd_fence: native registration and actual Sys_VM_Init phase,
  mandatory external scope, drained producer, complete actual
  VMM roster match and verification; explicit partial failure.
  V86_CLOSED is not a complete mapping fence or hardware proof.
  PM aliases, port bitmap verification and real execution scope
  remain separate. No affirmative scope default and no real
  router or producer admission caller yet.

See docs/v0250-vdd-fence.md for interface table and references.
Master native plan: 157 jobs. No native Watcom or Windows execution.
No SYSTEM.INI changes, no new probe or replacement .386 to install.

Next: real platform execution scope and cooperating PM producer
protocol, actual page/I/O routing and guest deferral/stop, then
system bootstrap/lifecycle router. Continue to batch native tests.

Validation: make test-all exit 0, 351 PASS lines. Focused tests
exercise actual VGA/ET4K models with native mocks (including roster
mismatch, pending producer, partial modifies, incomplete/failed
PTE verification and loss of scope); GNU as exact bytes and
freestanding GCC 32-bit syntax/critical layout pass. GCC uses a
minimal limits.h stand-in, not Watcom headers. No actual new native
runtime validation.
