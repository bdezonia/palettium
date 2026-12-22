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
    # Run both DOS roles with separate memory and the same report.
    (path/'conio.h').write_text("int getch(void);\n")
    with (path/'dos.h').open('a') as h:
        h.write("""
#define __far
void *model_bda(unsigned);
#define MK_FP(seg,off) model_bda(off)
""")
    (path/'switch.c').write_text("""
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include "dos.h"
static unsigned short cursor=0x0201;
static unsigned char page=0,mode=3;
void *model_bda(unsigned off)
{
    static unsigned char high[7]={24,16,0,1,2,3,4};
    static unsigned char rest[256];
    assert(off<256);
    if(off>=0x84 && off<=0x8a) return high+off-0x84;
    if(off==0x5e) return &cursor;
    if(off==0x62) return &page;
    if(off==0x49) return &mode;
    return rest+off;
}
int int86(int n,union REGS *in,union REGS *out)
{
    assert(n==0x2f);
    if(in->x.ax==0xe7a9) {
        unsigned op=in->x.di;
        out->x.ax=0x4453; out->x.bx=in->x.si;
        if(in->x.si==0x337) {
            unsigned i=op-0xd701,gen=i/6+1;
            out->x.si=1;
            if(op==0xd700) {
                out->x.cx=14; out->x.dx=0; out->x.di=3; return 0;
            }
            out->x.di=i;
            out->x.cx=0x9000|(gen<<4)|(i==13?0:7+i%6);
            out->x.dx=0xc200|(1u<<(gen-1));
            if(i==6) out->x.cx|=0x100;
            if(i==5 && getenv("PAL_DIFF")) out->x.dx=0x8100;
            return 0;
        }
        if(in->x.si==0x328) {
            out->x.si=0x1777; out->x.cx=out->x.dx=out->x.di=0x244c; return 0;
        }
        if(in->x.si==0x320) {
            out->x.si=0; out->x.dx=7; out->x.cx=3;
            out->x.di=getenv("PAL_PARTIAL")?0:24; return 0;
        }
        assert(in->x.si==0x0334);
        if(op==0xd156 && getenv("PAL_PARTIAL")) { out->x.si=0; return 0; }
        if(op==0xd15b || op==0xd15c) {
            out->x.si=0x177; out->x.cx=out->x.dx=op==0xd15b?0x244c:0x74;
            return 0;
        }
        if((op&15)==8 || (op&15)==9) {
            if(op==0xd158 && getenv("PAL_PARTIAL")) { out->x.si=0; return 0; }
            out->x.cx=0x1018; out->x.dx=0x0100; out->x.di=0x0302;
            out->x.si=0x104; return 0;
        }
        out->x.si=(op==0xd156 || op==0xd15a)?1:15;
        out->x.cx=0; out->x.dx=0x0102; out->x.di=cursor;
        return 0;
    }
    assert(in->x.ax==0x1600);
    out->x.ax=0x0a03; return 0;
}
int getch(void)
{
    int key=getchar();
    assert(key!=EOF);
    if(getenv("PAL_LOST")) cursor=0;
    return key;
}
""")
    subprocess.run(shlex.split(os.environ.get('CC','cc'))+
                   ['-std=c89','-pedantic','-Werror','-Wall','-DPAL_SWITCH_MODEL',
                    '-I'+temp,str(root/'dos/paldisp.c'),str(path/'switch.c'),
                    '-o',str(exe)],check=True)
    subprocess.run([str(exe),'/NEW'],cwd=path,input=b'\r',check=True,capture_output=True)
    report=(path/r'A:\PALDISP.TXT').read_text()
    assert 'VM_Critical_Init=0000' in report and 'VM_Init=0102' in report
    assert 'restored=0201' in report and 'marker absent' in report
    assert report.count('18 10 00 01 02 03 04 rows=25 height=16')==4
    assert 'A inactive at B critical [74]' in report
    partial=subprocess.run([str(exe),'/ALL'],cwd=path,input=b'\r',capture_output=True,
                           env=dict(os.environ,PAL_PARTIAL='1'))
    assert partial.returncode==1
    report=(path/r'A:\PALDISP.TXT').read_text()
    assert 'B init 0484' in report and 'SKIP: no complete B critical' in report
    assert 'timerPair=0' in report and 'marked=0' in report and 'restored=0201' in report
    for diff in (False,True):
        env=os.environ.copy()
        if diff: env['PAL_DIFF']='1'
        run=subprocess.run([str(exe),'/LIFE'],cwd=path,env=env,capture_output=True)
        report=(path/r'A:\PALDISP.TXT').read_text()
        assert run.returncode==int(diff) and 'full=2 reuse=1' in report
        assert ('target=out DIFF' in report)==diff
    for lost in (False,True):
        clients=[]
        try:
            for role in ('/A','/B'):
                env=os.environ.copy()
                if role=='/B' and lost:
                    env['PAL_LOST']='1'
                child=subprocess.Popen([str(exe),role],cwd=path,env=env,
                                       stdin=subprocess.PIPE,stdout=subprocess.PIPE)
                clients.append(child)
                assert b'v0331' in child.stdout.readline()
                child.stdout.readline()
                assert b'Esc cancels' in child.stdout.readline()
            for i,child in enumerate(clients):
                output=child.communicate(b'\r',timeout=3)[0]
                assert b'restored=0201' in output
                assert child.returncode==int(lost and i==1)
            report=(path/r'A:\PALDISP.TXT').read_text()
            assert ('PASS: A AND B' in report)==(not lost)
        finally:
            for child in clients:
                if child.poll() is None:
                    child.kill()
                    child.wait()
print('PASS: DOS cursor handshake, restore and changed marker refusal')
print('PASS: DOS timer-order verdict, missing callback, wrong ticket and stale probe')
