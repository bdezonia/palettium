# v0271 — early D0 global acquisition, late VM verification

Read docs/v0271-retirement-early-claim.md and the controlled native
test in docs/v0269-native-retirement-probe.md. Real v0270 report
shows D0 already globally/system claimed at Device_Init, writable
foreign backing (0012B267), no faults/retirements. Confirmed EMM386
disabled and exclusion configured. Do not force ownership.

Critical init now does global-only query, guarded assignment and
readback, independent of a VM. Device_Init proves current checked
system VM and retained global/system claims; PTE is diagnostic,
not mapped/accessed. Require actual guest claim at VM_Init and
again at ARM before any map. Only early proven ownership licenses
hook; missing/partial proof fails closed. No D0 change, no
production selected-VDD change or chipset-specific workaround.

Apply overlay, build both PALRET files, copy both fresh artifacts,
run one isolated Enhanced DOS test, expected BX=0271; send PALRET.TXT.
If early conflict, stop exploring arbitrary upper-memory pages and
reassess documented non-video qualification route. On PASS, bind
shared live byte/latch/scratch mediation, separately audit staged
selected-VDD init phases. No native production qualification yet.
