# v0198 — reinitialize S3 engine within VDD mode callback

## Native evidence

v0197 accelerated startup and physical engine smoke pass. User reports
corrupted screen after exiting DOS and hard reset; screenshot shows
blue and black incomplete desktop geometry. Two mode callbacks,
two engine rearms, two post-engine layout errors, zero completed RAM
replays. Initially MISC=EF, CRTC=3D4, CR40=F1, CR50=40, SR4=0E, GR4=00.
After both transitions MISC=04, CRTC cached 3D4, every CRTC read FF,
SR4=04, GR4=04. No engine timeout. This establishes that task-side
rearm/replay path changes actual VGA access/mapping, not simply that
a drawing ROP is wrong. The stage within that path is not proven.
Initial CR40 bit 0 was already on, so gate-only capture was insufficient.

## Further OEM interface evidence

Exact same supplied binaries as v0190 (fingerprints there).
The OEM driver restore callback (NE seg 1:A9A7–ABAC) does a BIOS
mode restore, sets engine gate and sets retained flags to 3
at AAA5. It issues engine port initialization (scissor and mask)
at AB57–AB77, *inside the callback*, before private service 0D
at AB9D–ABAC. The VDD mode loss code (LE object 1:572–580)
clears bit 1 of that retained flags word. This establishes the
observed lifecycle of the bit, not an unverified general S3 API.
No proprietary code or binary included here.

v0196/v0197 instead run all enhanced command access during the
first ordinary drawing task after return, with bit 1 always clear.
v0198 prepares the existing bounded synchronous engine in the
private VDD callback, normalizes verified bank zero, then records
the prepared flag via 0D. Initial software 0D remains unchanged;
after successful startup engine smoke, recapture with flags=3.
Engine preparation does not enable dispatch; only after verified
foreground RAM/palette replay does flags-only publication allow
hardware drawing. No command reinitialization in task-side sync.
The callback's bounded timeout sets diagnostics without calling
the task-only fault logger.

If callback rearm corrupts mapping without a timeout, abandon
acceleration for this Windows session, reenter mode using the
same callback's proven software BIOS route, and recapture flags=1.
No further engine rearm in that session. An actual engine timeout
quarantines access instead; software cannot safely replay an
uncertain in-flight command. Temporary video-register loans without
a mode callback use software instead of task-side rearm; an interrupted
submitted command requires actual mode reentry before aperture reuse.
The full-frame replay checks from v0197 remain. Software S3, ET4000,
standalone DOS engine and Standard engine behavior retain prior
default semantics. No new interpretation of the OEM engine-busy
byte or new private services. Native trapping/timing still experimental.

## Tests

236 host PASS reports; 17 VDD lifecycle scenarios. Verify engine
rearm is callback-local; engine dispatch stays off until replay;
capture flags=1/3 and correct Win16 far-call stack in source ABI
model; corrupted callback engine layout triggers software recovery;
late invalid layout refuses publication; timeout quarantines and
does not invoke task logger; temporary loan with pending command
waits for actual callback. Independent hardware model verifies
no duplicate ROP and RAM consistency as before. S3 ASan/UBSan pass.
No native assembler or 86Box here.

## Native trial

Apply over v0197. Rebuild S3:
    sh tools/build-palwin31-complete.sh ~/Downloads/vga.drv S3T64
Copy PS3T6431.DRV to active Windows SYSTEM, delete old PALLOG.TXT.
Same active SYSTEM.INI, S3Accel=1 and RenderTrace=0.
First boot, then single full-screen DOS DIR/EXIT, check desktop
before repaint and draw again. If clean, repeat Alt+Enter both ways.
Send PALLOG, even if hard reset. If engine abandoned=1 and display
works, software recovery passed but acceleration return still
unverified. If corrupted, revert S3Accel=0 before further tests.
No routine map, ET4000 or Standard repeat. Remember user wants to
move onto resource (.RES), VDD/grabber independence and install
simplification; avoid endless speculative engine timing tweaks.
