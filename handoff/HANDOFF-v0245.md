# v0245 — first actual VMM port trap candidate, not a VDD

Continue v0244. Native page backing/lifetimes qualified v0237/38,
v0242 isolated DLL build user-confirmed, v0243/44 host tested.
Research confirms Install_IO_Handler is Device_Init only, one
handler per port; global/local enables no independent result.
Do not hook VGA ports behind OEM VDD.

New opt-in PALPORT (undefined ID, no video I/O) registers one
fixed isolated non-video port 00E9h, uses VMM services 0096/0097
and 0098, observes per-VM scalar byte IN with independent generation
and count; read-only multiplex report and DOS reader. Never OUT,
never disable trapping, never touches VGA/page maps. Requires known
unused E9h on disposable 86Box, no hardware passthrough. If unable
to install reports refusal instead of replacing an incumbent.
Actual Watcom link and VMM service use NOT yet tested. Host tests
exercise callback identity, lifecycle/overflow/fault, reader
handshake, exact packer code/relocation rejection.

Meaningful single native Enhanced boot requested:
    sh windows/win31/vxd/build-portprobe.sh
    sh dos/build-vmm-portprobe.sh
Install only experimental device=PALPORT.386 under [386Enh];
normal VDD/DRV/grabber untouched. Two DOS prompts A and B; run
PALPORT C:\PORTA.TXT, PALPORT C:\PORTB.TXT, PALPORT C:\PORTA2.TXT
in A/B/A. Expected PASS, distinct gens, count increments 0->4,
0->4, 4->8. Return reports. Remove device line after experiment.
If pack rejects raw, preserve PALPORAW.386. Full instructions and
qualification limitations in docs/v0245-native-port-boundary.md.

Next: native isolated page reservation/map/revoke verification,
scheduler and actual VDD authority/service table. Do not treat
VMM page reservation as direct mapping, no raw video routes until
hidden-state/scratch/PM/DRV contract proven. No VESA or S3 OEM work.

Host regression: make test-all exited 0 (334 PASS lines, including
intentional reader negative scenarios); master native plan: 141 jobs
(no native tool invocations). See handoff/evidence/v0245-host-*.log.
