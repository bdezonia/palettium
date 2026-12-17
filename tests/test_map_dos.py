#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
import os
import subprocess
import tempfile
from pathlib import Path
exe=Path('tests/exes/palmap-dos-mock').resolve()
with tempfile.TemporaryDirectory() as d:
    report=Path(d)/'PALMAP.TXT'
    for mode,status,rc,matched in (
        ('pass','PASS: NATIVE ISOLATED V86 PAGE MAP',0,4096),
        ('refuse','REFUSED: MAPPING NOT QUALIFIED / NOT LIVE GUEST',1,None),
        ('vga','REFUSED: MAPPING NOT QUALIFIED / NOT LIVE GUEST',1,None),
        ('unaligned','REFUSED: MAPPING NOT QUALIFIED / NOT LIVE GUEST',1,None),
        ('wrong','NO RESPONSE / WRONG VERSION',2,None),
        ('dos','NOT WINDOWS 3.1x ENHANCED MODE',2,None),
        ('miss','FAIL: PAGE CONTENTS / MAPPING STATE',1,4095),
        ('changed','FAIL: PAGE CONTENTS / MAPPING STATE',1,4096)):
        r=subprocess.run([str(exe),str(report)],env={**os.environ,'PAL_MAP_MOCK':mode})
        txt=report.read_text()
        assert r.returncode==rc and 'Result: '+status in txt
        if matched is None:
            assert 'Matched bytes=' not in txt
        else:
            assert f'Matched bytes={matched} / 4096' in txt
print('PASS: DOS reader refuses unsafe/unaligned/unknown mappings and checks all 4096 bytes plus stable post-read report')
