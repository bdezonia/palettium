# v0226 — Shared video mapping and fault boundary

Read docs/v0226-video-mapping.md. Incremental patch atop v0225.
Shared C89 coordinator fences guest routes, performs registry ownership
transition, arms trapped routes, and only then permits dispatch. Failure
quarantines both guest and physical access; recovery explicitly re-fences,
releases/reset state and re-arms idle routes. A suspend or stop blocked
by failed fencing is retained and delivered before recovery re-enables
access. No direct raw page mappings are created.

Win3.1 scalar I/O and page adapters use the same generation, slot, owner
and backing checks. V86 page faults classify by page and binding only;
qualified decoded byte reads/writes use existing VGA memory pipeline,
including latches. No native decoder, instruction retirement, physical
fallback, or native hook installation is implied.

Full host regression exit zero, 286 PASS before final pending-lifecycle
enhancement; final focused map and register tests passed under strict C89
and ASan/UBSan (leak detection disabled). No new native testing required.

Next: native VMM ABI, loader and resident service boundaries, system VM
bootstrap and safe hook failure handling. PALPROBE remains a separate
static loader probe pending native qualification. Keep the native adapter
thin and reusable C89 core independent. No VESA or S3 OEM VDD debugging.
