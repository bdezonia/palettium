# Integration plan after v0370

The first release target is one self-contained Windows 3.1 ET4000AX package.
Keep C89, original resources, direct chipset programming and shared software
fallbacks. Keep hardware decisions behind the board interfaces. No VESA.

## First integration milestone · v0371

**Goal:** Open a normal windowed MS-DOS Prompt in 386 Enhanced mode and have
Palettium find and display its text without running PALDISP in that prompt.
The user should be able to type ordinary commands, see output change, close
the prompt and reopen it without displaying the previous session's text.

1. Trace the dependencies of the v0370 seed through the files below. The
   upload establishes the VM, initial text match, font, palette, stream
   ticket, checksum and viewer startup report. Removing only the upload
   leaves the other prerequisites unsatisfied.
2. Reuse the VDD lifecycle and current-VM checks to qualify one DOS guest
   initially. Exclude the system VM. Tie callbacks to a live generation,
   invalidate on teardown and reject stale callbacks or recycled handles.
   Make capture opt-in and avoid polling when no viewer is active.
3. Establish a trustworthy initial text page and glyph/palette source.
   Preserve the RAM and mapping checks. Do not assume that removing the
   initial byte comparison is safe. Refuse unsupported modes explicitly.
4. Let the viewer negotiate readiness without reading a DOS-written report.
   Publish a complete, consistent frame, then reuse change detection and
   redraw. Retain the last verified image only during the same VM lifetime.
5. Bundle startup, text changes, unchanged-screen suppression, close and
   reopen into one native run where feasible. Include useful failure stages
   in A:\PALDISP.TXT. Avoid another sequence of single-purpose probes.

This is a design target. Inspect the actual contracts before selecting the
implementation. Preserve /AUTO as a regression path. If the private lab
cannot establish a required fact safely, identify the specific missing VDD
integration point rather than weakening validation.

## Source map

| Area | Start here |
| --- | --- |
| Working PALPM lab | [DDB, V86 and PM entries](../windows/win31/vxd/palpm.S), [timer, event and page checks](../windows/win31/vxd/palauto.inc), [LE packer](../tools/build_palpm.py) |
| Current DOS dependency | [Initial capture and arm](../dos/palsnap.c), [workload](../dos/palwatch.h), [frame metadata](../windows/win31/pal_live.h) |
| Win16 viewer and reader | [Viewer](../windows/win31/palgrab.c), [negotiation](../windows/win31/pal_grab_loop.c), [reader](../windows/win31/pal_grab_read.c), [drawing calls](../windows/win31/pal_grab_calls.c) |
| Independent VDD work | [Sessions](../windows/win31/vxd/pal_vdd_session.c), [text](../windows/win31/vxd/pal_vdd_text.c), [updates](../windows/win31/vxd/pal_vdd_update.c), [system](../windows/win31/vxd/pal_vdd_system.c) |
| Windows contracts | [Check_Update_Soon callers](../docs/v0312-retail-update-soon.md), [stock grabber exports](../docs/v0351-vga-grabber-exports.txt), [context limits](HANDOFF-v0355.md) |

## After independent capture

- Integrate a real installable .3GR with the Windows DOS host. Establish
  actual calling conventions, lifetimes, redraw, cursor, selection and clipboard.
- Consolidate the replacement VDD, including service entry points and the
  tested lifecycle, update delivery, port and page handling. Verify switching,
  DOS graphics, multiple sessions and return to Windows and DOS.
- Complete ET4000AX DDI coverage, resource and mode validation, installation
  and performance work. Track the reported Windows responsiveness regression
  throughout. The cause is unconfirmed.
- Defer S3 Trio and other OS adapters until the reference package works.
  See [maintainer backlog](Palettium-backlog-v0316.md) for 3.11 consolidation,
  acceleration and the shared drawing API. Ignore its old pending-test status.

## Working agreement

The maintainer uses Ubuntu, Open Watcom v2 and 86Box with MS-DOS 6.22 and
Windows 3.1. Use Enhanced mode for routine runs. Request Standard mode only
for mode-specific work or a milestone regression. Favor larger integrated
changes, focused checks and minimal credit use. The maintainer runs routine
builds and VM tests. Never assume a locally tested binary is installed in the VM.
If a report looks stale, first check that the rebuilt files were copied.

Use fixed-width versions and small additive ZIP overlays. Provide exact commands,
output paths and VM steps directly in replies. Reuse PALDISP.TXT. Update the
current plan and startup note in place. Put release details in handoffs and
patch notes. Keep the root README concise. The archived plans are historical.
