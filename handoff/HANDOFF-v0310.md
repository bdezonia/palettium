# v0310 — resume from the qualified v0309 native baseline

Apply either v0310 overlay over v0309 and verify its files with
`sha256sum -c checksums/CHECKSUMS-v0310.sha256`. The installed PALVDBG.386
remains the reference. This evidence checkpoint requires no rebuild or VM run.

Read [the two native observations](../docs/v0310-system-only-handback.md).
The next implementation task is the shared Win3.1 VDD service contract.
Start at Check_Update_Soon in palvddentry.asm, palvupdstop.asm and
pal_vdd_public.c. Preserve explicit refusal until the service is qualified.
