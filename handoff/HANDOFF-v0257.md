# v0257 — standard VDD ownership route

Continue v0256, but supersede the experimental private client LDT and
per-render lease integration plan. The period DDK explicitly describes
a resident VDD physical VGA memory mapping and focus/page-fault based
ownership; see docs/v0257-native-vdd-route.md for exact reference,
mapping distinctions, concrete native shims and limitations.

The v0257 resident bus and owner demand mapping are native-shaped
implemented components, not a deployable independent VDD. Next wire
them into the real selected VDD context, physical owner port dispatch,
bootstrap/save/restore, and public services. Avoid fresh proof-only
abstractions and avoid adapting all DDI operations to a private
protocol. Do not change KERNEL's ordinary selector. Never export the
stable ring-0 mapping to client code.

No VESA, no OEM S3 acceleration changes, no repeat native diagnostics,
no new VM configuration or user runtime test for this incremental
overlay alone. Batch a meaningful selected-VDD qualification later.

Validation: focused video-register suite and complete host test-all
exit 0, 368 PASS lines including exact resident/owner page assembly
byte audit and both VGA and ET4000 foreground system and guest mapping
fixtures. Native inventory 175 planned jobs, no Watcom execution.
