# v0291 — causal owner observation and teardown evidence

Read docs/v0291-owner-observation-and-handback.md.
Actual v0290 trace 7E:A0 green 05 red 02, BOOTLOG(8) identical
to earlier log. Seed succeeded and owner shadow was subsequently
invalidated, before direct mapping. VM rebooted while copying log
after fatal return. No verified healthy DOS or normal handback.
Use disposable backed-up VM, screenshot first and cold restart
before accessing files after a failed boot.

Correct qualified passive inactive CRTC and active CR22 reads
with actual approved Misc/selector readback. No change to unknown
extension writes/reads, contradictory observation, mapping or
scratch gates. Both boards opt in explicitly. Retain first
invalidating event: C1..C8 read / D1..D8 write, right port,
green index or raw value. 7E and E0..FF fallback retained.
Red high bits independently record actual exit outcome without
overwriting frozen hex/green/low reason. 40h verified entry restore
and release, 80h sticky terminal failure, 20h no verified restore,
0 no outcome. This does not resolve or prove cause of reboot.
129 video, 14 native and three packer tests pass. Native pending.
Same PALVDBG.386 and INI. Resume v0292 based on native results.
