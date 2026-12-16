# v0239 — Initial private video image construction

## Native v0238 result

The user's actual BACK1.TXT is preserved verbatim in
handoff/evidence/v0238-native-BACK1.TXT. Native Windows Enhanced mode
(AX=0A03), 8/8 coherent report banks, epoch 26, checks 000F, tagged
3 and peak live 3: two guests created/initialized, one destroyed.
Three leases acquired, one freed, zero pending; two records attached,
one stopped/normal termination, survivor generation 3 stage 3.
All missed/refused/allocation failures, probe faults and physical
hardware attempts zero. PASS: NATIVE VM BACKING LIFETIMES.

This qualifies the tested native page-backed create/destroy/survivor
path. Final release of the system and surviving guest at Windows
shutdown was not observable in the live report; the shutdown path
remains host-tested. No additional probe run needed.

## Construction is distinct from allocation and ownership

The native observer deliberately creates INVALID buffers. Allocator
zero-fill is not video initialization: visible VRAM alone is also
insufficient. A usable private starting image contains all installed
VRAM in canonical plane order, ordinary register state and palette,
AC/DAC access shadow including partial transactions, four latches,
scratch address and compatible adapter-specific extensions.

The shared C89 storage layer now supports two explicitly selected
sources:

* a complete caller-qualified immutable private same-binding template
  (not an attached registry image);
* a RUNNABLE or SUSPENDED saved VM of the same registry, exact native
  handle/generation and no current physical grant. Caller must
  authorize copying the contents, not merely identify a source.

The destination must be a new CREATING record with invalid image,
unsaved slot and no bound dispatch. Binding identity is exact, not a
chip name/capacity comparison. Both leases and extension objects must
be independent; transfer scratch may not alias either. The platform
must serialize the entire operation and freeze all source producers.

Write the complete backing, then make a separate full read/compare
pass after **all** writes. This detects dropped writes, corruption,
and observable aliasing that immediate per-chunk checks can miss.
Use the existing 32-bit-or-wider offset type and a caller-provided
2..65535-byte buffer; no heap allocation or large temporary stack
image. Only after complete success transfer registers, access and
latches, scratch address and validity. Do not copy storage/registry
identity or guest binding. An extension callback is a typed private
copy, not a hardware restore: the ET4000AX adapter checks its initialized
binding, extension validity and segmented mapping compatibility.
Base VGA requires no callback. No VGA ports or aperture access.

Copy failure leaves the record INVALID and unpublished, including
when partial backing writes occurred. A complete retry, or ordinary
stop/destroy, is possible. No automatic retry or fallback. Distinct
wrappers alone cannot prove underlying stores do not alias; that
remains a provider contract. No generic extension byte-count guessing,
board configuration writes, timing invention or BIOS data fabrication.

Sequence:

    allocate and attach INVALID CREATING
        -> qualify/select appropriate private seed
        -> copy and independently verify all VRAM + private state
        -> explicit pal_vga_vm_storage_publish
        -> explicit rg_video_vm_ready
        -> platform mapping/dispatch policy
        -> physical grant only through exclusive owner/map transition

The storage publication structural check is shared with seeding;
it cannot certify a fabricated mode image or unqualified board.
No default VM cloning policy is installed. Guest raster phase/rate
is separately initialized by the platform, not a copy of a hardware
scanline or another guest's timing object. Existing native PALBACK
contains only lifetime code, not publication, clone or replay.

## Qualification and the next architecture boundary

A template needs genuine authority/provenance. The existing
capture/restore transaction is a mechanism for qualified hardware,
not a way to seize video from another active driver. Initial system
capture must take place only after exclusive video authority is
established, ordinary access and asynchronous producers are fenced,
the binding is qualified, and scratch/latches/AC/DAC shadow have
known provenance. Capture leaves display blank and access phases
normalized; the corresponding restore at the ownership boundary is
required before resuming the original client. No arbitrary boot
register table or ROM image is inserted.

New DOS VM initialization must use a source appropriate to that VM's
initial video/BIOS state and explicitly permitted contents. Do not
clone the live Windows desktop into every guest, copy screen contents
between unrelated guests, guess hidden access state, or assume a
configurable mode number supplies complete video state. The next
platform-facing task is to design and host-test the bootstrap
transaction and initial VM policy: how the system establishes the
first qualified image; where a guest receives its own initial video
state; how failure tears down partial state before any mapping/grant.
Continue using the proven native lifetime/page services. Only after
a coherent authority/initialization transition will a new native
video experiment be useful. Defer OEM S3 acceleration; no VESA.

## Verification and installation

The host hardware-model test captures complete IBM VGA 256KiB and
ET4000AX 1MiB images (nontrivial VRAM, partial AC/DAC state, scratch
and latches); constructs new independent leases; tests invalid
sources/generations/binding, required typed extension, source read
failure, middle write failure, verification read failure and alias
fault; retries and compares the entire backing. Explicit owner grant
and capture back to private state gates copying from a VM. A newly
seeded guest is then published, made runnable, and exercises the
actual IBM/ET4K private port and memory dispatch, with source backing
and latch evidence unchanged. On clone and guest dispatch paths
physical I/O counters are unchanged. The modeled explicit grant is
not a native VDD operation. Native seed qualification and native
Watcom compilation of the new seed code are not yet established.

Host-only incremental revision. No changes to SYSTEM.INI, PALBACK,
PALMEM, existing display drivers, grabbers or native service ABI.
No Windows VM test requested in v0239.

Full host regression exit 0, 321 PASS entries. Focused strict C89 and
ASan/UBSan exit 0 (leak detection disabled). Evidence logs:
handoff/evidence/v0239-host-focus.log and v0239-host-test-all.log.
