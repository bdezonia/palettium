# v0229 — explicit native lifecycle query

Increment atop v0228. Read docs/v0229-native-query-probe.md.
Maintainer built PALLIFE.386, audit PASS, CONST class absent warning,
no message box. No evidence the full runtime sequence passed.
Do not retry SHELL or infer callbacks failed.

PALQUERY.386 reuses pallife.c and adds a raw early-control-message
bitmap, sticky qualified bit and one Hook_V86_Int_Chain install
during Device_Init after system handle equality. It chains all
unmatched INT 2Fh requests, consumes only an exact six-word signature,
no private ID or hardware interaction. DOS PALVMM.EXE writes
PALVMM.TXT explicitly. Native ABI execution and response pending.
No VDD, port/page hooks, video memory or grabber changes.
Keep original display dependencies and no Standard retest.
If reply arrives but sequence is incomplete, examine raw bits and
stage rather than changing the hardware/backend. If no reply, isolate
hook install/dispatch independently. Qualify before integrating
production shared video ownership/VM registry. S3 OEM acceleration
remains deferred.

Host test scope: C89 query predicate, exact signature and low-word
response, report reader with simulated INT 2Fh, static LE mutation
checks and stale-output removal. No actual Watcom compiler or VMM
execution available in host test environment.

Full host test-all exit zero; 290 PASS lines. Focused C89 and DOS mock
passed, 11 Python LE audit tests passed, ASan/UBSan focused pass
(leak detection disabled). Native build and boot pending.
