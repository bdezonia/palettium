# v0190 — actual S3 OEM binaries examined; legacy bank prerequisite

Read docs/v0190-s3-oem-contract.md and HANDOFF-v0189.md,
HANDOFF-v0188.md, HANDOFF-v0185.md, START-NEW-CHAT.txt, VALIDATION.md.
User confirmed OEM S3 driver boots Enhanced with original INI.
Palettium with exact same settings except display.drv / Palettium
section hangs without PALLOG.TXT or WIN /B logs. Earlier trace with
VGA-derived config shows all logged startup DDI calls returning.
Both cursor mailboxes failed, EMM386 #06 intermittent, not localized.

User supplied S3TRIO.DRV, VDDS3764.386, S3911GRB.3GR. Local interface
analysis found OEM private API 0Ah registration retaining state,
flags and callback pointers, 0Dh register capture, 0Bh/0Ch optional
linear selector lifecycle; VDD has unguarded flags-pointer reads.
No proprietary contents distributed. The contract is not implemented
yet; it is unsafe to register dummy state. OEM also uses CR35/CR51
legacy banking, not our CR6A. v0190 implements the same backend's
legacy bank scheme for experimental Enhanced only, with reversible
five-bank isolation probe and failure rollback. Standard and DOS
unchanged. No further native test yet; finish VDD ABI/lifecycle
design before next VM trial. User has supplied necessary artifacts.
