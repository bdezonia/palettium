#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
import os
import subprocess
import tempfile
from pathlib import Path
exe=Path('tests/exes/palport-dos-mock').resolve()
with tempfile.TemporaryDirectory() as d:
    report=Path(d)/'PALPORT.TXT'
    for mode,status,rc,ins in (
        ('pass','PASS: NATIVE ISOLATED PORT TRAP',0,4),
        ('refuse','REFUSED: PORT NOT QUALIFIED / NOT LIVE GUEST',1,0),
        ('wrong','NO RESPONSE / WRONG VERSION',2,0),
        ('dos','NOT WINDOWS 3.1x ENHANCED MODE',2,0),
        ('miss','FAIL: TRAP RESPONSE / COUNTER',1,1),
        ('counter','FAIL: TRAP RESPONSE / COUNTER',1,4)):
        r=subprocess.run([str(exe),str(report)], env={**os.environ,'PAL_PORT_MOCK':mode})
        txt=report.read_text()
        assert r.returncode==rc and 'Result: '+status in txt
        assert sum(line.startswith('IN ') for line in txt.splitlines())==ins
print('PASS: DOS reader never reads port before exact live handshake, stops on mismatch and verifies real callback count')
