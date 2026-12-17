# v0262 — separate physical owner reachability from Win386

## Why this boundary matters

v0261 proved the host-side policy for finding an untouched canonical
VRAM row after direct owner page grants. Its resident Windows adapter
also decoded the ET4000 bank port, stored ET4000 extension registers,
and selected a qualified board enum. That is the wrong dependency
direction for a reusable driver framework. v0262 moves those rules out
of Windows without qualifying new modes or changing the renderer.

## Layering

* `windows/win31/vxd/pal_vdd_context`: native owner authorization,
  serialized scalar I/O, approved readback, VMM page-to-CPU-address
  translation, capture and restore. It accepts an optional prebound
  `PAL_VgaOwnerMap`, with an exact same-device context binding. No
  chipset includes, named board profiles, bank-port knowledge, or
  per-board state layout. A NULL map remains conservative.
* `hardware/vga_planar/vga_owner_map`: platform-independent VGA
  register-event tracking, union of possibly writable canonical row
  groups, verification workspace reuse, and selection of unmodified
  bytes from the last verified private image. The base IBM adapter
  uses the explicitly qualified 256KiB profile. Ordinary VGA rules
  are shared; unrecognized port/selector events do not imply that
  reachability is known. The existing shared qualification registry
  remains data, not a Windows board selector.
* `hardware/tseng/et4000ax/et4k_owner_map`: actual ET4000 context
  extension binding, bank readback/validation, qualified 1MiB profile,
  and mapping callback. It uses the shared monotone interval helper
  for the previously qualified sequential and bank-zero routed modes.
  Nonzero packed banks remain unqualified and fail closed.

The three `PAL_VgaOwnerMapOps` callbacks seed board state from a
verified restored private image, return a conservative canonical row
interval for the writable CPU block, and handle nonstandard register
events. Their inputs are hardware observations, not authorization or
proof supplied by a test-only platform callback. The read-only
readback facility is available only within a claimed, serialized
physical port operation; the board does not control VMM, map pages,
allocate, transfer VRAM, or issue extra physical writes. An unknown
extension read or write invalidates reachability. The ledger never
forgets exposure within an owner epoch and cannot reestablish lost
provenance by just observing a known bank later.

A VGA-compatible chipset supplies its own board state and qualified
row decoder at composition time. It can reuse the ordinary VGA
interval helper when that mapping is correct. It can supply a different
mapping and nonstandard port handlers without changes to the Win386
context source. This is a VGA-family interface, not a claim of arbitrary
non-VGA support; aliased/overloaded standard registers, new I/O widths,
and non-VGA architectures may need further hardware-family contracts.
The OS-independent `RG_VideoOps` boundary remains above this layer.

## Regression checks

`tests/test_vdd_chipset_boundary.py` builds the common and Win31
VDD sources plus the base VGA implementation with no chipset include
paths or chipset translation units. A relocatable host link allows
only enumerated native platform seams and C runtime symbols to remain
undefined. A source check rejects the old ET4000 register/profile
references in the context and shared owner-map modules. It is part of
`make -f makefiles/Makefile.videoregisters test`. This is in addition to
real IBM and ET4000 model tests sharing the identical Windows adapter.
It is not a production VxD link or native hardware proof.

## Next steps

* Qualify nonzero packed read/write-bank mapping with a **short sparse**
  physical test. Do not rerun the lengthy exhaustive latch test; CR22
  failed on this ET4000 and is not the resident route. Implement bank
  scaling only in the ET4000 decoder after actual evidence.
* Address ordinary BIOS/extension mode changes and full-capacity DOS
  owners. Unknown mode/route and exhausted scratch remain refused.
* Continue real system ownership, DDB/control/public services and
  grabber integration after those gates. No installable independent VDD
  yet. No source changes to the deployed display driver.

Keep the framework C89, reusable for Win3.1, WfW 3.11, 95 and 98,
and independent of VESA. No special cases in the OS adapter for one
board; do not broaden qualification by analogy.
