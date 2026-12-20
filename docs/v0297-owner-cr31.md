# v0297 — owner observation of CR31

The v0296 ET4000AX screenshot shows C5:D5 green 31h red 82h.
The first retained loss is now an active 03D5h read with CR31
selected. The returned data byte and any subsequent write are
unknown. No CR34 refusal is visible. BOOTLOG(20261220-053232).TXT
matches the previous 779-byte log through LoadSuccess = DISPLAY.drv.
The red display still indicates System_Exit returned OK with the
runtime failure flag set under the v0294 encoding. The cause and
normal DOS return remain unresolved.

## Model boundary

CR31 is outside the CR32–CR37 restore inventory. The
[DOSBox Tseng model](https://sources.debian.org/src/dosbox/0.74-3-3/src/hardware/vga_tseng.cpp/#L907)
models it as a readable general-purpose byte with possible clock
selection bits. That comparison does not establish behavior on
86Box or real boards. The selected 86Box ET4000AX 1 MiB backend
assumes a passive read and a side-effect-free identical rewrite
under the existing CR34 profile. This needs native qualification.

The first owner IN supplies the byte. Verify Misc, the active
selector and bank without reading the data port again. Keep the
byte only for this seeded physical epoch. A new seed discards it.
The sample never goes into the saved context, guest state or
restore/replay path. No startup probe or new port is required.

A later read must agree. An identical OUT after a sample uses
the existing CR34 fence and post-write verification of Misc,
selector, data and bank. As before, the physical owner issues
the original OUT. A refused write invalidates mapping authority
and is never replayed or undone by guessing. No register changes
are qualified. No common VGA or Windows code changed.

## Native trace and host coverage

- B1:xx green yy means a refused CR31 write requested xx after
  observing yy. It does not establish the latched value.
- C6 or D6 with index 31 indicates contradictory read or failed
  write verification. D5 with index 31 can mean no sample.
- The v0294 exit codes still apply.

Host fixtures cover both IOAS pairs, initial and repeated reads,
a new seed, exact byte and indexed word writes, remapping, missing
prior, high and low bit changes, unsafe control profile, bad selector,
bank, Misc, changed data and corrupted write readback.
