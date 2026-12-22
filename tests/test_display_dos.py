#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Exercise the DOS program's two-timer verdict with scripted INT replies."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as temp:
    path=Path(temp)
    (path/'dos.h').write_text("""
union REGS {
    struct { unsigned short ax,bx,cx,dx,si,di; } x;
    struct { unsigned char al,ah; } h;
};
int int86(int,union REGS *,union REGS *);
""")
    (path/'stub.c').write_text("""
#include <assert.h>
#include <stdlib.h>
#include "dos.h"
#include "pal_post_probe.h"
int int86(int n,union REGS *in,union REGS *out)
{
    unsigned mode=(unsigned)atoi(getenv("PAL_CASE"));
    unsigned op=in->x.di;
    assert(n==0x2f && in->x.si==PAL_POST_VERSION);
    if(mode==3) return 0;
    out->x.ax=PAL_POST_REPLY; out->x.bx=PAL_POST_VERSION;
    out->x.dx=7; out->x.si=0;
    if(op==PAL_POST_PAIR) {
        out->x.cx=PAL_POST_WAIT_TIMER; out->x.di=0;
    } else {
        assert(op==PAL_POST_STATUS);
        out->x.cx=PAL_POST_DONE; out->x.di=PAL_PAIR_SHORT;
        if(mode!=1) out->x.di|=PAL_PAIR_LONG;
        if(mode==2) out->x.dx=8;
    }
    return 0;
}
""")
    exe=path/'client'
    subprocess.run(shlex.split(os.environ.get('CC','cc'))+
                   ['-std=c89','-pedantic','-Werror','-Wall','-I'+temp,
                    '-I'+str(root/'windows/win31/vxd'),str(root/'dos/paldisp.c'),
                    str(path/'stub.c'),'-o',str(exe)],check=True)
    for mode,verdict in enumerate(('PASS: 5 MS BEFORE 40 MS','FAIL:',
                                   'REFUSED OR TICKET LOST','NO V0320 PROBE REPLY')):
        report=path/'named.txt'
        run=subprocess.run([str(exe),str(report)],cwd=path,capture_output=True,
                           env=dict(os.environ,PAL_CASE=str(mode)))
        lines=report.read_text().splitlines()
        assert lines[-1].startswith(verdict) and len(lines)==3
        assert run.returncode==(0 if mode==0 else 1)
        assert not (path/'PALDISP.TXT').exists()
print('PASS: DOS timer-order verdict, missing callback, wrong ticket and stale probe')
