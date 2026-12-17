# v0249 — VDD descriptor and control/callback entry

Continue v0248. Accepted v0245/v0246 native results remain sufficient.
Stage original 56-byte VDD_DDB ID 000Ah SDK 030Ah and fourteen fixed
service relocations. Init order 28000000h is a candidate from later
header lineage, not independently verified for Win3.1. Device version
1.0 candidate; no fake VDD_Get_Version or other service. PM and V86
API slots unresolved pending exact requirements. No link recipe.

palvddentry.asm implements actual register-saving control/page/I/O
entry ABI. C89 control startup gate calls v0248 reserve/register and
requires actual platform router; later lifecycle forwarded, failures
terminal, shutdown invalidates registration. Private I/O completion
uses real shared guest port dispatcher with registration, mapping,
system, port inventory and actual current serialized proof. Only
HANDLED allows native return. Exact EAX/EBX page hook args; actual
page resolver unresolved. Win3.1 DDK explicitly says not to rely on
CR2, EBP not client frame. Unhandled callback goes to documented
nonreturn Fatal_Error_Handler; bring-up only, whole-session exit
is NOT the desired runtime policy. No dummy page/API/service
implementations or affirmative proof. No installable .386.

Native master plan 153 jobs; focused actual VGA/ET4K host model and
GNU as descriptor/entry-byte and relocation audit; no actual Watcom,
LE or Windows runtime. No Windows installation or test requested.
See docs/v0249-vdd-entry.md for exact facts and limitations.

Next: platform scheduler/current-VM proof and PM producer fencing;
real page fault and physical I/O completion; per-VM stop/deferral.
Connect v0243 system bootstrap and lifetime/registry via real router.
Qualify init order and required VDD APIs/service table with matched
grabber. No OEM S3 debugging or VESA dependence.

Validation: make test-all exit 0, 348 PASS lines. GCC freestanding
32-bit frame size and offsets pass with minimal limits.h stand-in
(host lacks 32-bit libc headers). GNU as descriptor and exact code
audit pass. Watcom/native runtime not executed.
