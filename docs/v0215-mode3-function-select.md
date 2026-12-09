# v0215 — VGA mode 3 function-select correction

Both real-mode v0214 reports (IBM VGA 256 KiB and ET4000AX
1024 KiB, 86Box) passed modes 0, 1 and 2 (16 cases each)
and reported exactly the same failure:

    Mismatch destination index=0 expected=90 actual=9A
    Write case mode=3 logic=2 variant=1
    FAIL: memory phase=write pipeline
    Text restored=03 page 0
    Result exit code=1

Original reports preserved in handoff/evidence. Neither report
reached the read or address-mapping stages. No new hardware
address decoder can be inferred from these reports.

## Cause

The v0213 model applied GC03 function select only in modes
0 and 2. IBM's VGA/XGA Technical Reference (May 1992 preliminary
draft), VGA Function pp. 2-39 (Fig. 2-17), 2-82 (Data Rotate
Register) and 2-85 (Fig. 2-76), describes applying the function
in modes 0, 2 and 3. Mode 3 selects the set/reset value and
uses the rotated CPU byte AND GC08 as its effective bit mask,
but uses the same ALU on the data and prior latches. Mode 1
copies the latches without an ALU.

Reference:
https://ardent-tool.com/video/IBM_VGA_XGA_Technical_Reference_Manual_May92.pdf#page=103

In the failing case, for plane 0:

* Prior latch = 9A.
* Set/reset (GC00=08) selects a zero data byte for plane 0.
* CPU=56, rotate right one = 2B; initial bit mask=FF.
* Previous implementation: (00 & 2B) | (9A & D4) = 90.
* Correct OR function: (00 | 9A) & 2B, combined with
  preserved latch bits (9A & D4), yields 9A.

This reproduces both native observations without introducing
a per-chip option or changing address decoding. The specification
and both independent VM configurations agree; this is not a
bare-metal qualification.

## Changes

The shared mode-3 datapath now passes through the same logical
function as modes 0 and 2. Mode 1 is unchanged. This covers
effect reporting, known-byte derivation with unknown latches,
scratch provenance and private virtual writes automatically.

Update the independent scalar host bit oracle and the mock
CPU aperture model; add fixed mode-3 expected vectors and the
exact native failure regression. The native diagnostic retains
all 64 previous write cases and adds 4 full-mask mode-3 cases
with mixed set/reset bits, nontrivial old latch bytes and all
four logical operations. This distinguishes replace, AND,
OR and XOR, including the previously weak AND coverage.

A mock with mode-3 ALU intentionally disabled fails the updated
qualification. The MEMORY runner now attempts the read stage and
each independent mapping measurement after a write mismatch,
using freshly verified BIOS layouts for every phase. Initial
adapter/layout refusal still stops all destructive work. Report
still exits nonzero on any failed phase or text recovery failure.
No claim that an unmeasured mapping is safe to virtualize.

## Native retest

Apply the v0215 patch over v0214, rebuild and copy the newly
built PALVCTX.EXE into both disposable real-DOS VMs:

    sh dos/build-vctx.sh
    PALVCTX MEMORY 256
    PALVCTX MEMORY ET4K 1024

The first MEMORY command is for IBM VGA, the second for ET4K
1 MiB. Each produces PALVCTX.TXT: save separately. Expected
68/68 writes, 260/260 reads, 2/2 mapping observations, text
restored and exit 0. Return even a failing report: the separate
mapping observations may still be present. No other native
qualification requested. See v0214 for destructive test warnings.

## Next architectural boundary

Keep the address decoder unresolved until actual marker/latch
placement is measured. Memory-port virtualization must eventually
consume per-VM register state and the existing AC/DAC shadow in
bus order. Keep guest port interception and scheduling policy in
the OS adapter, register shadow/ALU in reusable C89 modules, and
hardware address mapping in the shared VGA decoder plus minimal
extension backend. Do not conflate CPU address decode with
display scanout/grabber interpretation. Any unsupported port or
mapping must refuse rather than synthesize a plausible state.
No changes to production Windows drivers in v0215.
