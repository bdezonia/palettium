# v0245 — qualify native VMM I/O trapping before taking VGA ownership

## Architecture and documented boundaries

The first-system bootstrap and independent fresh DOS text seed
(v0243/v0244) depend on an actual exclusive device owner.
A native DOS VM lifecycle, fixed page allocation, or successful
initial image is not proof of hardware authority.

The period Windows 3.1 references establish several points:

* VMM dispatches all Sys_Critical_Init controls before any Device_Init
  controls, using initialization ordering within each phase. Most
  setup belongs in Device_Init. Init_Complete is not a substitute for
  hardware hook registration (KB Q74472).
* Install_IO_Handler is a Device_Init service. EDX identifies the
  port, ESI the callback. Carry indicates failure; success installs
  one handler per port and enables trapping. This precludes claiming
  another active VDD's video ports merely because Palettium has
  loaded a second VxD.
* Enable_Global_Trapping and Enable_Local_Trapping change the I/O
  permission policy for a port; the local call takes the VM handle
  in EBX. Neither provides an independent readback / success result.
  Observed actual callback delivery is the next useful evidence.
* An I/O callback receives EBX (current VM), ECX (operation), EDX
  (port), EBP (client frame), with EAX carrying output or returning
  an input. Native scalar IN return differs from a V86 INT 2F hook
  modifying the client register frame. The existing portable VGA
  scalar envelope is intentionally not yet a native callback.
* Page reservation, page-present state, physical mapping and
  instruction emulation are distinct. Period docs describe
  Get_Device_V86_Pages_Array, Assign_Device_V86_Pages,
  Hook_V86_Page, MapIntoV86, PhysIntoV86, ModifyPageBits and
  MapPhysToLinear. The page hook gets a page number, not a decoded
  instruction. Assigning pages alone gives no physical mapping.
  Global reservation during Device_Init uses zero VM handle.
  A critical section alone does not exclude time-critical VMs.
  The final VDD must establish actual scheduler and producer
  fences, not infer exclusivity from one service.

Period VDD examples use physical mapping for a selected full-screen
VM and private or not-present pages for others. This is a useful
initial architecture candidate, including a documented suspend
policy for unsupported background VRAM operations until foreground
access is available. Do not assume all VGA mappings are ordinary
linear private bytes. In particular the Win16 display driver's
existing protected-mode __A000H path and unobserved raw DOS aperture
access require an explicit ownership and hidden-state policy.
Untracked aperture reads destroy latch provenance; unobserved
writes can invalidate scratch. The current RG_VideoMap arm contract
does not allow raw mappings; this revision does not relax it. A
future selected-owner direct route needs an explicit qualification
and revocation protocol (including PM mappings and DRV cooperation,
exact latch/scratch preservation or a justified initialization
boundary). Do not silently permit raw mappings or discard old
latches on arbitrary VM switching. No blind default I/O or page
fault pass-through.

The DDB, VDD reserved device identity (000Ah from published
interface tables), Windows-facing service table, message-mode
controls, grabber PM API and actual startup order still must be
established against the 3.1 contracts before any replacement.
Existing read-only native probes and OEM/stock VDD stay as controls.
The original VDD must eventually own the reserved device identity
and all of its resources, rather than hooking around an incumbent.
No existing S3 acceleration investigation.

## Native experiment: PALPORT

One dedicated, non-video diagnostic port 00E9h in a confirmed
disposable 86Box VM with no other device/software using that port
and no hardware passthrough. This is NOT a claim that 00E9h is
universally free or harmless, nor a driver to leave installed.
Do not run on real hardware. Only the explicit opt-in test EXE
issues IN; no physical OUT instructions anywhere in this experiment,
and no VGA register, aperture or page mapping operations.

PALPORT.386 uses the previously accepted native query wrapper and
LE packaging pattern, undefined device ID and late init order.
No native exports/services/PM API except the standard DDB entry.
In Device_Init verify actual system handle, call Install_IO_Handler
(00010096h) on the fixed port exactly once. On carry failure do not
try again or disable the existing handler; install only the
read-only query so the DOS reader reports refusal. On success call
Enable_Global_Trapping (00010097h) for that port. At VM_Init of each
directly observed new DOS guest, call Enable_Local_Trapping
(00010098h) using its exact current native handle. No disable or
unhook; the hook lives for this Windows session. If installing the
separate query hook fails, the existing init wrapper aborts boot
rather than returning with partially initialized diagnostics.

New x86 bridge is small: save flags and all registers, call C89
with copied scalar EAX/EBX/ECX/EDX plus resident diagnostic state,
restore all registers except EAX result, no client frame changes.
No physical I/O, scheduler calls, memory allocation, or raw page
manipulation in this callback. Only exact byte-IN encoding ECX=0
and the fixed port for an initialized observed guest is accepted
as a measurement. Its returned AL is a deterministic non-FF token
computed from the guest generation and its READ counter. Unexpected
operations fault the diagnostic and return an all-ones sentinel,
not physical I/O. This intentionally non-video test does NOT
provide a solution for arbitrary unhandled native I/O (especially
string I/O). Never deploy this handler on a real device.

State is diagnostic-limited to two simultaneous guests, with
monotonic generation and separate read counters. VM_Init provides
a local-enable attempt, NOT proof that the local state changed;
real callback delivery is the test. Stop/terminate/destroy prevents
further evidence for that generation; handle reuse gets a fresh
counter. Overflow, unexpected access, and shutdown refuse further
evidence rather than blocking ordinary VM creation. No changes to
shared video owner/registry or existing native probes.

The DOS reader verifies Enhanced mode and exact private query
signature/version, installed flag, ready guest, zero faults.
Only then executes four fixed byte INs (stops at first mismatch).
Verify count increased by four, same generation and no unexpected
callbacks by a second query, so a coincidental hardware value
does not count as PASS. No client address/pointer or command in the
query. Even if trapping did not take effect, the reader makes only
a single read before a mismatch stops it (or at most four if data
happen to match); no writes. Use only the confirmed unused test port
configuration described above. The query remains read-only.

## Native test — one Enhanced session

Apply v0245 over v0244. From repository root:

    sh windows/win31/vxd/build-portprobe.sh
    sh dos/build-vmm-portprobe.sh

The real new Open Watcom link/LE packing and actual Win386 services
are not tested in this executor. If pack rejects actual output,
preserve build/vxd/PALPORAW.386 and build error. Do not install raw.

On a disposable known 86Box VM (IBM VGA or ET4000AX; no need for
both), verify that no other software/device uses E9h. Back up
SYSTEM.INI and shut Windows down before copying the new
build/vxd/PALPORT.386 into C:\WINDOWS\SYSTEM. Under [386Enh],
remove any previous experimental PAL*.386 device lines and add
exactly:

    device=PALPORT.386

Keep the existing normal VDD, display driver and grabber unchanged.
No other PAL diagnostic devices are required. Copy the freshly built
build/dos/PALPORT.EXE to your DOS utility directory. Boot Windows
Enhanced mode once. Open two independent DOS prompts A and B,
not nested COMMAND.COM sessions. No other DOS VMs for this test.
In A, then B, then A again, run:

    PALPORT C:\PORTA.TXT
    PALPORT C:\PORTB.TXT
    PALPORT C:\PORTA2.TXT

Each command runs in the respective DOS window. Return the three
reports regardless of PASS/FAIL. Expected if qualified: all PASS,
A and B distinct generations (typically 1 and 2); before/after
reads 0/4, 0/4 and 4/8 for the second A run. No unexpected
callbacks. This qualifies actual accepted install/enable and
per-VM scalar read callback delivery under these specific test
conditions, NOT actual VGA port ownership or success of mapping
services. A refusal/fault produces a report without arbitrary
writes. On startup failure restore snapshot; if no response/wrong
version first verify the copied .386 and .EXE. Remove PALPORT.386
device line before normal use (shutdown/restart removes trap).
No S3, Standard-mode, or repeated master build needed for this test.

Next, after evidence: isolated native page assignment/map/revoke
experiment (only deliberately reserved non-video pages), scheduler
and producer boundary, then actual VDD reserved resource and
service ABI, with matched Win16 driver/3GR interface.

## Reference sources (ABI facts only, original code)

- Microsoft KB Q74472, initialization phases:
  https://www.betaarchive.com/wiki/index.php/Microsoft_KB_Archive/74472
- Norton, Writing Windows Device Drivers, 1992, ch. 6/7/9,
  appendix F pp. 283–285, 297–298, 326–328, 334–337,
  350, 362–363: https://www.bitsavers.org/pdf/microsoft/windows_3.1/Norton_-_Writing_Windows_Device_Drivers_1992.pdf
- Microsoft Windows 3.0 DDK Virtual Device Adaptation Guide
  sec. 20.3 (earlier matching register contract):
  https://www.pcjs.org/documents/books/mspl13/win/w3ddkvxd/
- RBIL VMM service number list (0096/0097/0098, corroborated
  documented names from period sources; actual 3.1 call pending):
  https://www.delorie.com/djgpp/doc/rbinter/it/65/12.html
- RBIL VDD device number and service numbers (later additions
  distinguishable; do not use later Win9x ordinals):
  https://delorie.com/djgpp/doc/rbinter/it/73/12.html

All new source independently authored; no DDK sample or OEM
binary is a build input. LE packer adds a narrowly audited port
profile using existing compatibility format. It checks the exact
fixed-port/ordinal/carry branches, local handle argument,
relative callback target, scalar stack ABI, resident state
relocation and compiler-call destinations. Host fixture tests
corrupt every non-relocatable shim byte and refuse ambiguous
callback/state targets; existing pack profiles remain unchanged.
