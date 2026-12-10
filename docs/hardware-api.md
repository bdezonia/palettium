# Palettium hardware binding, v0.5

This is an incremental extension of the existing `RG_Device`, `RG_Ops`, and
`RG_VramOps` API. No existing rasterizer entry points or test sources changed.

`RG_Hardware` manages the lifecycle of *one* 8-bit indexed card and mode:

* `initialize`, `set_mode` (required): establish hardware and an actual stride;
* `read_byte`, `write_byte` (required): access logical framebuffer offsets,
  hiding any 64 KB bank switching inside the backend;
* `set_palette` (optional): accept 8-bit RGB components; backend handles DAC
  quantization if needed;
* `install_accel` (optional): replace selected `device->ops` function pointers,
  leaving the remaining software defaults untouched;
* `shutdown` (optional): clean up, including failed mode setup.

All backend storage is caller-owned. Zero-initialize `RG_HwBinding` once before
first use. Do not copy, reset, or reuse a live binding until `rg_hw_close`.
The backend must arrange for valid VRAM to remain accessible throughout a binding.
`RG_Hardware` is an interface contract, **not an ET4000 driver**. An ET4000AX
implementation can use all-software drawing; W32 acceleration can be added
later by overriding a single operation at a time. The same hardware module
will be called by four separate Windows OS adapters.

## Build and test

From the repository root: `make test`. `hardware-test` checks a simulated
banked surface, palette callback, opt-in override, fallback, double-open
rejection, and cleanup after failed mode selection.

## Boundaries and known work

The library neither probes ISA ports nor implements a Windows GDI ABI. Those
belong to OS-service and chipset-specific modules. For 16-bit Windows, keep
framebuffer offsets at least 32 bits and use callback VRAM access (not near
pointer arithmetic over a 307200-byte screen).

Initial implementation uses byte-at-a-time access, not bulk bank-aware transfer.
It is designed for correctness; performance can be improved without changing
`RG_Ops`. A separate low-level service layer may be needed for OS-specific
port I/O and mapping. No device is claimed supported yet.

## v0131 optional block storage

The preceding byte-only description is historical. Providers can now assign
`RG_Device.read_block` and `write_block` after initialization (including from
`install_accel`), using the same logical offset and storage context as the
byte callbacks. The shared binary byte-row path uses these when available.
No hardware acceleration or OS-specific pointer is required. See
[v0131 contract](v0131-block-storage.md) for bounds, lifetime, and fallback
requirements. Rebuild against the new device layout.


## v0203 exclusive physical ownership

`RG_Hardware` and the raster binding remain unchanged. The separate
[video ownership policy](v0203-video-ownership.md) coordinates complete
caller-owned snapshots and exclusive grants across clients; hardware
capture/restore and platform serialization are adapter responsibilities.
This is not yet part of the native DRV or VDD.


## v0204 hardware-side context foundations

[Normalized VGA register images and ET4000AX packed VRAM](v0204-video-registers.md)
are separate hardware-side components, with exact-size status-returning
`RG_VideoStore` backing. Existing drawing interfaces are unchanged.
Full VM state, planar memory and hidden state are not yet covered.


## v0205 base-VGA plane memory

[Full four-plane transfer and explicit latch experiment](v0205-vga-planes.md)
uses RG_VideoStore backing with status-returning aperture callbacks.
The experimental latch save requires authoritative original scratch bytes;
never assume an unused offscreen address. Existing raster bindings
unchanged, no native integration yet.


## v0208 hidden video access phases

[Tracked AC/DAC access state](v0208-hidden-video-access.md) adds a
per-client C89 shadow of partial guest byte transactions, independent
of both the renderer and the OS adapter. The ordinary register image
normalizes access phase; the shadow is necessary for continuation.
The ET4000AX extension boundary gates bank replay on exact matched
inventory. Both are host-tested components, not a complete VM context.

## v0210 composite video context

The [composite VGA context](v0210-video-context.md) is a C89
hardware-side transaction for use underneath the exclusive owner
manager. It preserves full physical planes, latches, visible
register/DAC state and tracked AC/DAC partial phases. A stable
chipset adapter supplies extra inventory and bank mapping if
needed; the ET4000AX implementation uses existing shared routines.
The OS adapter must qualify timing transitions, maintain exact
scratch write provenance and serialize/revoke all hardware access.
Host-tested only; separate from the renderer and production DDI.

## v0213 guest memory datapath

The [resolved VGA memory model](v0213-guest-memory.md) is shared
between physical completed-write observation (scratch provenance)
and private saved-image read/write. Address resolution is an
explicit chipset/platform responsibility, separate from the pure
byte pipeline; the initial decoder supports verified sequential
A000 windows only. ET4000AX selects the appropriate read/write
bank without physical I/O. No renderer coupling. The OS adapter
is responsible for serialized ownership, accurate guest state,
and revoking saved permission on invalid backing.

## v0217 routed guest access

[Independent byte and latch routing](v0217-routed-guest-memory.md)
uses the native v0216 address observations to resolve the CPU data
row and read-latch row separately. The new private byte service
checks the existing exclusive owner manager under caller serialization,
dispatches a pure board decoder, and invalidates saved permission on
a backing fault. Routed reads support mode 0; chained writes use
a restricted ordinary replacement model pending post-write latch
qualification. Sequential full datapath is unchanged. This is an
OS-neutral boundary, not a VMM trap handler or production VDD.

## v0218 guest port state

[Private VGA ports](v0218-guest-port-state.md) operate directly on
the saved register and hidden AC/DAC state using the same owner
permission gate as private memory. Accepted guest register edits
feed the existing byte/latch decoder; a caller supplies a virtual
status source and explicit DAC commit capability. Refused events
do not consume an access, including atomic indexed word writes.
No physical I/O, timing/IRQ/extension emulation or VMM hooks.

## v0219 chipset-specific private port boundary

[ET4000AX guest ports](v0219-et4k-guest-ports.md) use the same
private VGA grant and image binding, with base events delegated
to the baseline service. Bank state lives exclusively in the
existing extension inventory. The segmented capacity guard is
shared with the memory decoder. KEY/mode-control transitions
are refused because the current replay cannot preserve arbitrary
lock or incomplete KEY state; no generic VGA dependency on ET4K.

## v0220 virtual VGA timing

[Virtual raster status](v0220-virtual-vga-timing.md) is a shared
per-VM provider with explicit elapsed character clocks and
normalized timing. The PAL_VgaPortModel status callback now
receives the exact saved register image. The provider rejects
cross-VM use and never advances on read; the guest-port service
retains responsibility for AC phase reset. OS adapters must
establish timing/profile eligibility, rebase on mode change,
convert elapsed time and ensure polling progress. No physical
raster phase restoration or IRQ emulation.

## v0222 observed guest capability profiles

[Native profiles](v0222-native-capability-profiles.md) combine
measured DAC commit, status7, address layout and restricted routed
write capability. Selection is explicit and capacity-checked, not
a detector. Timing init takes a bit7 policy. The generic DAC model
retains both commit policies, and the generic raster generator
provides optional inverse VR. The board adapter still owns banking
and mapping eligibility. KEY semantics remain unqualified.

## v0223 per-VM dispatch

[Guest dispatch](v0223-guest-vm-dispatch.md) gives OS adapters a
stable per-VM object with explicit port width, byte memory, timing
rebase and advance operations. IBM uses generic baseline decode;
ET4000AX supplies board checks, bank decode and extension port
handling. The common dispatcher never falls through to hardware.
The owner snapshot serial changes when a snapshot is republished,
requiring an explicit new raster profile/rate after physical capture.
Rational clock conversion retains fractional character clocks without
64-bit arithmetic. OS VM-handle lifecycle, mapping/trap delivery and
serialization remain the platform adapter's responsibility.

## v0224 VM lifecycle

[VM handle association](v0224-vm-lifecycle.md) is independent of VGA
and the OS ABI. Caller-allocated registry entries associate opaque
32-bit handles and nonrecycled generations with actual owner slots.
The lifecycle gates distinguish runnable guest execution, physical
ownership and read-only saved presentation. Creation, ready,
suspend/resume, stop and destroy are explicit. Actual trap/mapping
revocation and dispatcher binding are serialized platform duties;
never bypass the registry or treat a logical grant as an OS mapping.

## v0225 Windows 3.1 I/O boundary

[Win3.1 scalar I/O adapter](v0225-win31-io-adapter.md) translates
the native register argument values into byte IN/OUT and atomic
indexed-word OUT calls. It resolves the VM handle through the
registry and validates generation/slot/owner/backing identity.
Only a completed private operation is handled. Foreground actions,
unsupported I/O, bad frames and faults are distinct unconsumed
outcomes. No actual VMM hooks, mapping changes or instruction
retirement; native services and synchronization remain OS duties.

## v0226 mapping and page boundary

[Mapping policy](v0226-video-mapping.md) wraps registry/owner
transitions with platform-supplied fence and arm callbacks and
closes both physical and private dispatch gates during transactions
or mapping faults. Actual OS fences and scheduler exclusion are
platform duties. Win3.1 I/O and page adapters share one exact guest
binding check; page-hook classification does not consume a byte or
map RAM. A separately qualified decoded-byte request uses the
existing VGA memory pipeline. No native hook, mapping or instruction
retirement is performed.
