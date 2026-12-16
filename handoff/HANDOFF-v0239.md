# v0239 — native backing PASS; complete private image seeding

BACK1.TXT confirms native v0238: 8/8 banks, peak live 3, independent
system+2 guests, one destroyed, acquired 3 / freed 1 / pending 0,
survivor generation 3 stage 3, zero errors and hardware attempts.
Exact report in evidence/v0238-native-BACK1.TXT. Shutdown of final
surviving/system records remains host-tested; no more PALBACK run.

New shared C89 seed API accepts an explicitly qualified detached
template or exact saved/nonphysical VM in same registry. Copies all
canonical VRAM then rereads separately, invalid on failure; copies
registers, AC/DAC shadow, latches, scratch and a board-specific
extension image. ET4000AX pure typed extra callback, no hardware.
No publication, readiness, mapping, grants or raster phase implied.
Host test starts from complete modeled hardware captures, exercises
real private dispatch on constructed images plus explicit modeled
ownership handoff, failure injection and source isolation.

No Windows config/driver/probe changes and no native test requested.
Next: explicit bootstrap authority and initial guest video/BIOS
state policy; then compose initial snapshot + allocation + mapping
into independently owned VDD. Do NOT capture against running OEM
VDD, guess initial register/latch state, clone desktop into guests,
or debug OEM S3 acceleration. See docs/v0239-initial-image-seeding.md.

Full host test-all exit 0, 321 PASS entries (previous 319 plus the
two modeled seeding tests). Strict C89 and focused ASan/UBSan exit
0; leak detection disabled. See evidence/v0239-host-*.log.
