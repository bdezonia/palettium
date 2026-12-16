# v0244 — independent initial DOS VM video context

## Architectural choice

v0243 establishes the first authoritative system image at an
explicitly authorized startup boundary. That system image must
preserve the system VM's real content. A newly created DOS VM is
different: it needs compatible firmware video state, not a copy
of a Windows desktop, a boot console's contents, another guest,
or uninitialized VRAM. v0239's explicit full-image cloning remains
useful for other authorized operations, but is not the fresh DOS
guest policy.

Use the *first* captured system image only as a source of
firmware-compatible mode parameters and approved glyphs, during
the same serialized, exclusively owned startup boundary. Do not
retain its screen, other fonts, or unused video memory. A small
caller-owned immutable seed is enough; no extra full VRAM lease
and no new driver or ROM resource blob. None of the firmware font
bytes are distributed by this patch. Source firmware compatibility,
permission to share the selected font and palette, board eligibility,
and associated BIOS state are explicit platform responsibilities.

For the first implementation, deliberately qualify ordinary
80-column, 25-row color text, BIOS mode 03h, 16 scanlines per
character, 4 KiB text pages, page zero, map-zero font, bank zero,
running sequencer and standard VGA text route. No alternate active
font maps, graphics startup, nonzero extension banks, arbitrary
register timing or chipset-specific mode tables. This is a shared
baseline, not a restriction on future supported modes. An unavailable
seed need not prevent a successful system bootstrap, but new guests
requiring this seed must stay blocked until a qualified source exists.

## Startup template construction and activation

`vga_text_seed.h/.c` adds a caller-owned private seed retaining:

* the complete captured supported VGA register/palette state and
  normalized AC/DAC access shadow;
* the matching private, typed extension inventory, if any (ET4000AX
  reuses the existing segmented compatibility check, adding bank-zero
  eligibility only; no extension programming);
* 256 by 16 active glyph scanlines extracted from canonical plane 2,
  map zero, with 32-byte slots. Other 16 bytes per slot and all
  inactive glyph maps are explicitly excluded; space must be blank;
* two exact firmware video information byte ranges from the BIOS
  Data Area: 0040:0049..0066 and 0040:0084..008A. The platform
  reads them at the same qualified boundary; this code does not
  access BIOS memory. Validate mode, columns, page size/start,
  active page, CRTC port, rows and character height; cursor shape
  must agree with captured hardware. Preserve the other measured
  fields in these ranges and set all eight target cursor locations
  and target CRTC cursor location to zero.

The two BIOS ranges include the relevant standard mode, screen,
cursor and video option fields. Background references (register
semantics, not copied firmware or software):

* BIOS video fields: https://flint.cs.yale.edu/feng/research/BIOS/Resources/assembly/videoinformation.html
* Text plane roles/font addressing: Cirrus Logic CL-GD542x Technical
  Reference Manual, section 5.5 SR3, page 159 of PDF:
  https://www.bitsavers.org/components/cirrusLogic/graphics/CL_GD542X_Technical_Reference_Manual_199505.pdf
* Actual existing 86Box aligned odd/even CPU address evidence:
  docs/v0216-address-provenance.md, docs/v0221-native-qualification.md,
  and v0216/v0221 native reports under handoff/evidence.

Only the initial capture callback may build the candidate. It
checks exact initial system generation, sole creating entry, map
busy, owner switching with no grant, actual complete private
image, no previous publication, normalized access and qualified
shape. Read from the verified private backing, no physical I/O
or source mutation. A candidate cannot be used during capture,
restore or arm. Immediately after the coordinator returns,
`pal_vga_text_seed_accept` accepts only its successful result
with matching current system physical grant and first snapshot
serial. If bootstrap fails, discard the candidate; no late
acceptance after recovery. Caller owns candidate and extra lifetime,
including retiring before map/registry/binding teardown.

## Fresh private guest image

The platform must install appropriate genuine BIOS/ROM/IVT and
per-VM conventional-memory state for that exact new VM, including
the seed's expected video-information bytes, and verify the bytes
from the guest. The shared constructor compares these exact bytes
before any writes. It does not copy an entire BDA or IVT, change
firmware, execute INT 10h, or guess BIOS vectors, firmware pointers
or additional machine state. Keep the guest unscheduled and its
routes fenced through publication/readiness and binding.

`pal_vga_vm_storage_seed_text` uses the same creating-image
preflight as the older clone operations. Requires a sealed seed
from the same live map/registry/binding and system generation,
valid map policy, fresh exact non-system reference and independent
destination backing. No use after system stop or during map fault.
All backing (including all physical banks) is generated directly:

* Eight 4 KiB text pages; each 80x25 page has 2,000 space/07h
  cells; the skipped 96-byte CPU page tail is zero.
* The existing qualified aligned odd/even canonical layout uses
  the even CPU offset as the plane row; plane 0 character,
  plane 1 attribute. Do not assume another adapter has this
  organization from its chipset name. Existing native evidence
  covers sampled byte routes, not every physical display address.
  Platform qualification of this full-page display mapping is
  required before hardware use.
* Plane 2 active glyph data only, otherwise zeros; entire plane 3
  and all remaining padding/banks zero. Select a verified zero row
  at the end of each plane and explicitly choose zero target
  latches. Copy the captured normalized AC/DAC shadow.

Read and compare all bytes after all writes, so detectable silent
alias or corruption and read/write errors prevent validity. The
seed remains unchanged; no physical I/O. A failure leaves destination
unpublished/invalid; stop/destroy or explicitly retry all bytes.
A provider must still guarantee independence from other leases.
Then publish, mark ready and establish routes using existing
registry/map policy; no grant until the ordinary owner transaction.
No change to normal exact capture/restore or native lifetime probes.

## Model and platform limits

The fixture starts with deliberately nonblank source system text,
unrelated hidden latches, nonzero system cursor, dirty VRAM/font
padding and actual model capture. The seed is constructed inside
the actual v0243 capture callback on both IBM VGA and ET4K models.
Tests cover wrong reference and BIOS mode, unknown access phase,
alternate font map, font source read fault, nonzero extension bank,
failed arm invalidating a candidate, guest BIOS mismatch, stale
handle, full backing write/read/alias faults, all generated bytes,
virtual B800 reads/writes, ordinary physical replay and return to
unchanged system contents, and recycled handle receiving a fresh
blank image. No aperture or port operation occurs during guest seed
construction or private dispatch.

The mode-shape checks are intentionally not a complete scanout
or firmware qualification. Host fake registers are test fixtures,
not distributed VGA mode settings. The real Win386 VDD must still
establish authoritative device-init order, guest scheduling/traps,
BIOS data and IVT handling, capture authorization and accurate
font/scanout provenance. Next architectural step: study the public
Win386 VMM/VDD initialization contracts and implement a native
authority/mapping boundary in stages, keeping existing read-only
native diagnostics as controls. Later qualify the firmware text
source and native blank guest display on known IBM VGA and ET4K
systems. A new runtime test at this host-only checkpoint would not
exercise the new path. No VESA, no S3 OEM troubleshooting, no
Windows configuration change.

## Validation

* Root `make test-all` exits 0, 330 PASS entries; existing
  expected-negative diagnostics appear in the log.
* Focused strict C89 register/VRAM test passes normally and with
  ASan/UBSan (LeakSanitizer disabled for this executor).
* Native-list: 138 planned jobs, including 16-bit and 32-bit
  compilation of the new text seed source. No real Watcom invocation.
