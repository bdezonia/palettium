/* Host DOS mock for planar_probe; separate planes and standard BIOS pixel
 * read semantics, not an emulator of VGA latches or real scanout. */
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include "dos.h"
#include "conio.h"
static unsigned mode=3u, seqi, gci, crtci, reading, keys;
static unsigned seq[256], gc[256], crtc[256];
static unsigned ac[32], aci, ac_data, pas;
static unsigned dac[256][3], dac_read, dac_write, rd_component, wr_component;
static unsigned dac_mask, palette_writes, mask_accesses, bios_pixels;
static const unsigned expected_dac[16][3]={
    {0,0,0},{32,0,0},{0,32,0},{32,32,0},
    {0,0,32},{32,0,32},{0,32,32},{32,32,32},
    {48,48,48},{63,0,0},{0,63,0},{63,63,0},
    {0,0,63},{63,0,63},{0,63,63},{63,63,63}
};
static void check_palette(void)
{
    unsigned i,j;
    assert(pas && !ac_data);
    assert(ac[0x10]==0x21 && ac[0x12]==0x2f && ac[0x14]==0);
    assert(dac_mask==255 && palette_writes==48);
    for(i=0;i<16;++i) {
        assert(ac[i]==i);
        for(j=0;j<3;++j) assert(dac[i][j]==expected_dac[i][j]);
    }
    /* Unrelated DAC entries preserved. */
    assert(dac[16][0]==13 && dac[16][1]==17 && dac[16][2]==19);
}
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
            if (mode==0x12u) assert(pas);
            mode=3u;
        } else {
            assert(in->h.al==0x12);
            if (getenv("PAL_REFUSE")) break;
            mode=0x12u;
            seq[4]=getenv("PAL_BAD_LAYOUT")?0x0e:0x06;
            gc[5]=0; gc[6]=5;
            crtc[0x13]=40; crtc[0x14]=0; crtc[0x17]=0xe3;
            ac[0x10]=getenv("PAL_BAD_ACMODE")?0x61:0xa1;
            ac[0x12]=0x20; ac[0x14]=15; pas=1; ac_data=1;
            dac_mask=0x0f; dac[16][0]=13; dac[16][1]=17; dac[16][2]=19;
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
        ++bios_pixels;
        if(palette_writes) {
            assert(pas);
            if(getenv("PAL_DRIFT") && bios_pixels==16) dac[8][0]^=1;
        }
        break;
    default: assert(0);
    }
    return 0;
}
int inp(unsigned port)
{
    switch (port) {
    case 0x3cc: return getenv("PAL_MONO")?0:1;
    case 0x3da: case 0x3ba:
        assert(port==(getenv("PAL_MONO")?0x3ba:0x3da));
        ac_data=0; return 0;
    case 0x3c1:
        assert(!pas && ac_data);
        return ac[aci];
    case 0x3c6:
        assert(++mask_accesses==1);
        return dac_mask;
    case 0x3c9: {
        unsigned value=dac[dac_read][rd_component];
        assert(dac_read<16);
        if(++rd_component==3) { rd_component=0; ++dac_read; }
        return value;
    }
    case 0x3c4: return seqi;
    case 0x3c5: return seq[seqi];
    case 0x3ce: return gci;
    case 0x3cf: return gc[gci];
    case 0x3d4: case 0x3b4: return crtci;
    case 0x3d5: case 0x3b5: return crtc[crtci];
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
    case 0x3d4: case 0x3b4: crtci=v; break;
    case 0x3c0:
        if(!ac_data) { aci=v&31u; pas=(v&32u)!=0; ac_data=1; }
        else {
            assert(!pas && aci<0x15);
            ac[aci]=(getenv("PAL_BAD_ATTR") && aci==5)?2:v;
            ac_data=0;
        }
        break;
    case 0x3c6:
        assert(++mask_accesses==1);
        dac_mask=getenv("PAL_BAD_MASK")?0x0f:v; break;
    case 0x3c7:
        dac_read=v; rd_component=0; mask_accesses=0; break;
    case 0x3c8:
        dac_write=v; wr_component=0; mask_accesses=0; break;
    case 0x3c9:
        assert(dac_write<16 && v<=63 && !pas);
        dac[dac_write][wr_component]=(getenv("PAL_BAD_DAC") &&
             dac_write==8 && wr_component==0)?0:v;
        ++palette_writes;
        if(++wr_component==3) { wr_component=0; ++dac_write; }
        break;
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
/* Actual backend accessors model independent four-plane latches.
 * The old DOS probe uses mock_dos_fp only in mode 0. */
static unsigned char latches[4];
static unsigned latch_address;
static int latch_valid;
unsigned char mock_planar_read(unsigned addr)
{
    unsigned p;
    assert(mode==0x12u && addr<38400u && !(gc[5]&8u) && gc[4]<4u);
    for(p=0;p<4u;++p) latches[p]=vram[p][addr];
    latch_address=addr; latch_valid=1;
    return latches[gc[4]];
}
void mock_planar_write(unsigned addr,unsigned char value)
{
    unsigned p,input,mask=gc[8];
    assert(mode==0x12u && addr<38400u && gc[1]==0 && gc[3]==0);
    assert((gc[5]&3u)==0u || (gc[5]&3u)==2u);
    if(mask!=255u) assert(latch_valid && latch_address==addr);
    for(p=0;p<4u;++p) if(seq[2]&(1u<<p)) {
        input=(gc[5]&3u)==2u?((value&(1u<<p))?255u:0u):value;
        vram[p][addr]=(unsigned char)((input&mask)|(latches[p]&~mask));
    }
    latch_valid=0;
}
int getch(void)
{
    static const int sequence[]={27,32,0,'Q',13,'q'};
    assert(mode==0x12u && keys<sizeof(sequence)/sizeof(sequence[0]));
    if(palette_writes) {check_palette(); assert(bios_pixels==16u);}
    return sequence[keys++];
}
