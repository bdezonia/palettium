# v0298 — checked sequencer repeats and blocked configuration evidence

The v0297 ET4000AX screenshot shows D5:C5 green 06h red 82h.
The first retained loss is a write to 03C5h with SR06 selected.
The screenshot gives neither the requested data nor the prior byte.
It does not prove which CR31 operations preceded this write.
BOOTLOG(20261220-055132).TXT matches the previous 779 bytes through
LoadSuccess = DISPLAY.drv. No INITDONE=Display. The v0294 exit
encoding indicates System_Exit returned OK with the runtime failure
flag set. The cause and normal handback remain open.

## Physical owner

The [Tseng ET4000 data book, printed pp. 142–143](https://ardent-tool.com/datasheets/Tseng_ET4000_Databook_1990.pdf#page=143)
describes sequencer state and auxiliary mode at SR06 and SR07.
The existing ET4000AX restore inventory includes both bytes.
Use the normalized effective port and index in the shared ET
control lookup before OUT and the actual post-selector index
after OUT. An indexed word's low byte can replace the old index.

Only a full-byte repeat under the existing control profile can
preserve the epoch. The existing projection closes exposed pages
before the physical OUT. Require exact Misc, selector, data and
bank readback. No synthesized writes or inventory updates. A
changed request is forwarded as before and invalidates authority
for subsequent mapping. No guest access, reset or clock changes
are qualified. No ET register constants in the Windows adapter.

## Interpreting traced failures

- 86:xx or 87:xx shows a refused SR06 or SR07 request xx. Green
  is the original saved byte. Equal values can indicate an
  unsupported control profile.
- D6:C5 green 06 or 07 indicates failed post-write verification.
- A configuration can block access even when the register shadow
  remains valid. For that case retain the first blocking SR00,
  SR01 or Misc request as 50:xx, 51:xx or 52:xx respectively.
  Green is the previous shadow byte. An explicit later loss still
  has priority. Logging adds no hardware probes or new permission.
- The v0294 shutdown codes are unchanged.

Host tests cover both SR indices, scalar and atomic word writes,
closure before OUT, no duplicate writes, remapping, bad readback,
changed bits, failed fence and generic VGA refusal. A reset/release
test verifies first-request retention. Clock and Misc diagnostic
tests exercise the planner without issuing physical clock changes.
Native verification remains pending.
