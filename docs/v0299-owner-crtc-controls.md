# v0299 — physical CRTC control writes

The v0298 ET4000AX trace is D5:D5 green 35h red 82h. The first
retained loss is an OUT at 03D5h with CR35 selected. Green is the
index. The requested byte, prior byte and actual latched value are
unknown. BOOTLOG(20261220-060435).TXT matches the preceding 779
bytes through LoadSuccess = DISPLAY.drv. No INITDONE=Display.
Under v0294 red 82h reports System_Exit returning OK with the
runtime failure flag set. Normal DOS handback remains unverified.

## Scope

The [ET4000 data book, printed p. 135](https://ardent-tool.com/datasheets/Tseng_ET4000_Databook_1990.pdf#page=136)
describes CR35 overflow, synchronization, alternate read-modify-write
and interlace controls. CR11 bit 7 can protect part of CR35. An
unchanged post-write value alone cannot establish that the original
request was an exact repeat. The physical owner map now rejects a
seed with CR35 bit 6 set because its memory model assumes ordinary
VGA reads. This gate is at owner-map initialization. It does not
extend the earlier hardware capture logic to alternate RMW modes.

The selected 86Box ET4000AX backend uses a single saved-byte lookup
for CR32–CR37 and SR06–SR07. Read observation, indexed word forecast
and byte completion agree on the effective index and active port.
The CR31 observed-byte rule stays separate.

Only an exact repeat under the existing control profile qualifies.
Close existing mappings before the owner OUT. Verify full Misc,
selector, actual data and bank before retaining the mapping epoch.
No write replay, inventory replacement, altered guest policy or new
Windows chipset logic. The backend assumes identical writes to the
saved controls are safe under these conditions on this emulated
profile. Further native testing is required.

## Evidence

B2 through B7 identify refused CR32 through CR37 writes. B5:xx
green yy means a CR35 request xx against saved yy, regardless of
what hardware latched. D6:D5 green 35 indicates failed post-write
verification. See v0294 for shutdown codes.

Host tests cover both active port pairs, byte and indexed word,
mapping closure, unchanged coverage, remapping, changed requests
for all six indices, ignored protected CR35 changes, bad readback
and rejection of an alternate-RMW seed. Only focused host suites
were rerun for this overlay.
