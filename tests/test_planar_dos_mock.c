/* Host DOS mock for planar_probe; separate planes and standard BIOS pixel
 * read semantics, not an emulator of VGA latches or real scanout. */
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include "dos.h"
#include "conio.h"
static unsigned mode=3u, seqi, gci, crtci, reading, keys;
static unsigned seq[256], gc[256], crtc[256];
static unsigned char vram[4][65536UL];
void mock_planar_direction(unsigned is_read)
{
    reading=is_read;
}
int int86(int number,union REGS *in,union REGS *out)
{
    unsigned x,y,p,result;
    assert(number==0x10);
    switch (in->h.ah) {
    case 0:
        if (in->h.al==3u) {
            if (keys) assert(keys==6u);
            mode=3u;
        } else {
            assert(in->h.al==0x12);
            if (getenv("PAL_REFUSE")) break;
            mode=0x12u;
            seq[4]=getenv("PAL_BAD_LAYOUT")?0x0e:0x06;
            gc[5]=0; gc[6]=5;
            crtc[0x13]=40; crtc[0x14]=0; crtc[0x17]=0xe3;
        }
        break;
    case 0x0f: out->h.al=(unsigned char)mode; break;
    case 0x0d:
        assert(mode==0x12u);
        x=in->x.cx; y=in->x.dx;
        assert(x<640u && y<480u);
        result=0;
        for (p=0;p<4;++p)
            if (vram[p][(unsigned long)y*80UL+x/8u]&(128u>>(x&7u)))
                result|=1u<<p;
        out->h.al=(unsigned char)result;
        break;
    default: assert(0);
    }
    return 0;
}
int inp(unsigned port)
{
    switch (port) {
    case 0x3cc: return 1;
    case 0x3c4: return seqi;
    case 0x3c5: return seq[seqi];
    case 0x3ce: return gci;
    case 0x3cf: return gc[gci];
    case 0x3d4: return crtci;
    case 0x3d5: return crtc[crtci];
    default: assert(0); return 0;
    }
}
int outp(unsigned port,int val)
{
    unsigned v=(unsigned)val;
    assert(v<256u);
    switch (port) {
    case 0x3c4: seqi=v; break;
    case 0x3c5: seq[seqi]=v; break;
    case 0x3ce: gci=v; break;
    case 0x3cf: gc[gci]=v; break;
    case 0x3d4: crtci=v; break;
    default: assert(0);
    }
    return val;
}
void *mock_dos_fp(unsigned segment,unsigned offset)
{
    unsigned p;
    assert(mode==0x12u && segment==0xa000u && offset<38400u);
    if (reading) p=gc[4];
    else {
        assert(gc[1]==0 && gc[3]==0 && gc[8]==255);
        for (p=0;p<4;++p) if (seq[2]==(1u<<p)) break;
    }
    assert(p<4u);
    return &vram[getenv("PAL_ALIAS")?0:p][offset];
}
int getch(void)
{
    static const int sequence[]={27,32,0,'Q',13,'q'};
    assert(mode==0x12u && keys<sizeof(sequence)/sizeof(sequence[0]));
    return sequence[keys++];
}
