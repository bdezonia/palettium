#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
import os
from pathlib import Path
import subprocess
import tempfile

exe=Path('tests/exes/vmm-observe-mock').resolve()
with tempfile.TemporaryDirectory() as td:
    report=Path(td)/'SECOND.TXT'
    for mode,rc,status in (
        ('outside',2,'NOT WINDOWS 3.1x ENHANCED MODE'),
        ('missing',2,'NO RESPONSE'), ('partial',2,'INCOMPLETE RESPONSE'),
        ('unstable',2,'UNSTABLE EPOCH'), ('bad',1,'INVALID FIELDS'),
        ('overflow',1,'INVALID FIELDS'), ('other',1,'REGISTRY INCOMPLETE'),
        ('pass',0,'PASS: CURRENT GUEST REGISTRY'),
        ('retry',0,'PASS: CURRENT GUEST REGISTRY')):
        report.write_text('stale')
        p=subprocess.run([str(exe),'SECOND.TXT'],cwd=td,
                         env=dict(os.environ,PAL_OBS_MOCK=mode),capture_output=True,text=True)
        assert p.returncode==rc,(mode,p)
        s=report.read_text()
        assert status in s and 'stale' not in s,(mode,s)
        if mode=='unstable': assert 'Read attempts: 3' in s
        if mode=='retry': assert 'Read attempts: 2' in s
        if mode in ('pass','retry'):
            assert 'created=2 initialized=2 stopped=1 destroyed=1' in s
            assert 'registered guests=1' in s and 'generation=3' in s
        if mode=='outside': assert 'Bank 0' not in s
print('PASS: DOS bank report, alternate filename, consistent epoch, partial/missing/invalid/overflow refusal')
