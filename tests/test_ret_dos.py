#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
import os
import subprocess
import tempfile
from pathlib import Path

exe=Path('tests/exes/palret-dos-mock').resolve()
with tempfile.TemporaryDirectory() as d:
    report=Path(d)/'PALRET.TXT'
    for mode,rc,executed in (
        ('pass',0,True),('lost',1,True),('debug',1,True),('badreg',1,True),('duplicate',1,True),
        ('refused',2,False),('alloc',2,False),('wrong',2,False),('dos',2,False)):
        r=subprocess.run([str(exe),str(report)],env={**os.environ,'PAL_RET_MOCK':mode})
        txt=report.read_text()
        assert r.returncode==rc
        assert ('Client DX:AX=' in txt)==executed
        if executed:
            assert 'ARM CB0=43210001 ms=FFFFFFFF' in txt
            assert 'FINISH CB0=43210001 ms=00000000 reentry=0 debugger=0' in txt
            if mode=='debug': assert 'INCOMPLETE: CHECK V86 CONTEXT REPORT' in txt
            assert 'Fault flags first=00030202 last=00030202' in txt
            assert 'Allocation detail=1 (eligible) pages_low=0001 PTE=001A0007' in txt
            assert 'Client detail=1 (eligible) ARM stage=9 callback=00500000' in txt
            assert 'Client PTE first=000FA007 last=000FA007' in txt
            assert 'ARM code=00020100 PFN=002CD000' in txt
            assert 'Critical_Init pre_C0_DF=00000000 post_C0_DF=00010000' in txt
            assert 'Reservation detail=1 (eligible) observed=1FFF system_D0_PTE=000D0001' in txt
        if mode=='pass':
            assert 'Prior page retained across remap' in txt
            for end,code in [('retained',1),('pass',0)]:
                r=subprocess.run([str(exe),'/END',str(report)],env={**os.environ,'PAL_RET_MOCK':end})
                assert r.returncode==code and report.read_text().startswith(txt)
            assert 'NUL mapped, closed and RAM freed' in report.read_text()
        if mode=='lost': assert 'Remap mismatch offset=0FFF' in txt
        if mode=='refused':
            assert 'Reservation detail=4 (early global claim set) observed=047F' in txt
            assert 'Device_Init global_C0_DF=00010000 system_C0_DF=00010000' in txt
            assert 'Critical_Init pre_C0_DF=00010000 post_C0_DF=00000000' in txt
        if mode=='alloc':
            assert 'Allocation detail=9 (PTE access) pages_low=0001 PTE=001A0005' in txt
            assert 'Client detail=' not in txt
        if mode in ('wrong','dos'):
            assert 'Reservation detail=' not in txt
        assert ('Result: PASS:' in txt)==(rc==0)
print('PASS: DOS retirement reporter requires qualified version/state, exact client sentinels, two faults/two retirements and records full flags')
