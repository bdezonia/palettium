# v0262 — chipset-neutral Windows owner context

Read docs/v0262-owner-map-boundary.md and the v0261 scratch coverage
document. Windows no longer decodes ET4000 bank or extension state;
it binds the common owner-map interface. Standard VGA event observation
and the conservative scratch coverage ledger live in the hardware
family layer. IBM VGA and ET4000 each have real mapping adapters;
ET4000-specific banking and extension state live only in its backend.
Binding identity, existing qualified profiles and fail-closed policy
remain mandatory. No new packed nonzero bank mapping or native mode
claim; no changes to the installed driver.

The new regression test compiles/relocatable-links the whole common
VDD and VGA family subset without any chipset include directories or
source files, with explicit unresolved native-seam whitelist. Both
actual board models share the Win31 context adapter in existing host
round trips. See handoff/VALIDATION.md for exact test evidence.

Next use a short sparse native packed-bank qualification, not another
full-iteration latch diagnostic. Add verified packed-bank math only to
the ET4000 backend. Address BIOS/extension transitions, scratch for
full-capacity foreground DOS, and actual selected-VDD integration.
Do not revive CR22 or the retired private-selector approach. No VESA.
