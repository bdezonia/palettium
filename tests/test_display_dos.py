#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Exercise the DOS program's verdict and retry policy with scripted INT replies."""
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
    static unsigned count,ticket;
    unsigned mode=(unsigned)atoi(getenv("PAL_CASE"));
    if(n==0x16) {
        assert(count<4 && in->h.ah==((count&1)?0x11:1));
        ++count;
    } else if(in->x.ax!=0x1680) {
        unsigned op=in->x.di;
        assert(n==0x2f && in->x.si==PAL_POST_VERSION);
        out->x.ax=PAL_POST_REPLY; out->x.bx=PAL_POST_VERSION;
        if(op==PAL_POST_RACE) { ++ticket; count=0; out->x.cx=PAL_POST_WAIT_TIMER; out->x.di=4; }
        else {
            assert(op==PAL_POST_STATUS && count==4);
            out->x.cx=PAL_POST_DONE;
            out->x.di=mode==1 || (mode==0 && ticket==1)?5:0x406;
            if(mode==2) out->x.di=0x407;
        }
        out->x.dx=ticket; out->x.si=0;
    }
    return 0;
}
""")
    exe=path/'client'
    subprocess.run(shlex.split(os.environ.get('CC','cc'))+
                   ['-std=c89','-pedantic','-Werror','-Wall','-I'+temp,
                    '-I'+str(root/'windows/win31/vxd'),str(root/'dos/paldisp.c'),
                    str(path/'stub.c'),'-o',str(exe)],check=True)
    for mode,attempts,verdict in [(0,2,'PASS: FOURTH POLL'),(1,4,'TIMER WON:'),(2,1,'FAIL:')]:
        report=path/'named.txt'
        run=subprocess.run([str(exe),str(report)],cwd=path,capture_output=True,
                           env=dict(os.environ,PAL_CASE=str(mode)))
        lines=report.read_text().splitlines()
        assert lines[-1].startswith(verdict) and len(lines)==attempts+2
        assert run.returncode==(0 if mode==0 else 1)
        assert not (path/'PALDISP.TXT').exists()
print('PASS: explicit DOS report, BIOS calls, bounded timer retries and fourth-poll verdict')
