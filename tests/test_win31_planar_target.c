/* Integration over actual staged mode-12 screen fixture, real DDB
 * providers, independent raw plane storage and per-bit ROP oracle. */
#include <stdio.h>
#include <string.h>
#include "pal_planar_target.h"
#define CHECK(e) do {if(!(e)) {fprintf(stderr,"FAIL target %d: %s\n",__LINE__,#e);return 1;}} while(0)
#define BANKS 8
static rg_u8 ram[BANKS][65536],expected[BANKS][65536];
static const unsigned sels[BANKS]={0x2004,0x200c,0x2014,0x3004,0x300c,0x4004,0x5004,0x6004};
static unsigned long reads,writes,faults;
static unsigned bank(unsigned sel)
{
    unsigned i;
    for(i=0;i<BANKS;++i) if(sels[i]==sel) return i;
    return BANKS;
}
static rg_u8 rd(void *ctx,PAL_U16 sel,PAL_U16 off)
{
    unsigned i=bank(sel);
    (void)ctx; ++reads;
    if(i>=BANKS) {++faults;return 0;}
    return ram[i][off];
}
static void wr(void *ctx,PAL_U16 sel,PAL_U16 off,rg_u8 val)
{
    unsigned i=bank(sel);
    (void)ctx; ++writes;
    if(i>=BANKS) {++faults;return;}
    ram[i][off]=val;
}
static void header(PAL_BITMAP16 *b,unsigned planes,unsigned w,unsigned h,
                   unsigned pitch,unsigned sel,unsigned off,unsigned scans)
{
    memset(b,0,sizeof(*b));
    b->bmPlanes=(unsigned char)planes; b->bmBitsPixel=1;
    b->bmWidth=(PAL_S16)w; b->bmHeight=(PAL_S16)h;
    b->bmWidthBytes=(PAL_S16)pitch; b->bmWidthPlanes=(PAL_U32)pitch*h;
    b->bmBits=((PAL_U32)sel<<16)|off;
    if(scans) {
        b->bmScanSegment=(PAL_S16)scans; b->bmSegmentIndex=8;
        b->bmFillBytes=(PAL_S16)(65536UL-(unsigned long)scans*pitch*planes);
    }
}
/* Independent bit plane oracle, does not invoke production mapping. */
static void raw_set(rg_u8 bytes[BANKS][65536],const PAL_BITMAP16 *b,
                    unsigned x,unsigned y,unsigned val)
{
    unsigned n,sel=(unsigned)(b->bmBits>>16),row=y,idx,mask=128u>>(x%8u);
    unsigned long off=b->bmBits&65535UL;
    if(b->bmSegmentIndex) {
        sel+=8u*(y/(unsigned)b->bmScanSegment);
        row=y%(unsigned)b->bmScanSegment;
    }
    idx=bank(sel);
    for(n=0;n<b->bmPlanes;++n) {
        unsigned long pos=off+((unsigned long)row*b->bmPlanes+n)*
            (unsigned)b->bmWidthBytes+x/8u;
        bytes[idx][pos]=(rg_u8)((bytes[idx][pos]&~mask)|
                              ((val&(1u<<n))?mask:0u));
    }
}
static unsigned oracle(unsigned rop,unsigned p,unsigned s,unsigned d,unsigned mask)
{
    unsigned bit,v=0;
    for(bit=1;bit<=mask;bit<<=1)
        if(rop&(1u<<((p&bit?4u:0u)+(s&bit?2u:0u)+(d&bit?1u:0u)))) v|=bit;
    return v;
}
static unsigned init_value(unsigned kind,unsigned x,unsigned y)
{
    return (x*3u+y*5u+kind)&(kind==2u?1u:15u);
}
int test_planar_targets(PAL_PlanarScreen *h,PAL_U32 token)
{
    PAL_BITMAP16 small,mono,huge,huge_mono,conflict,invalid;
    PAL_PlanarTarget t[3],alias,ht,hm,bad;
    PAL_PlanarMemory io;
    PAL_PlanarMaskColors colors;
    PAL_U32 pattern,v,previous;
    unsigned d,s,c,x,y,sv,dv,want,dm,source_y;
    unsigned long before;
    int found;
    io.cookie=0; io.read=rd; io.write=wr;
    colors.text=3; colors.background=12;
    header(&small,4,19,7,4,0x5004,12,0);
    header(&mono,1,19,7,4,0x6004,8,0);
    header(&huge,4,641,480,82,0x2004,0,199);
    header(&huge_mono,1,641,820,82,0x3004,0,799);
    t[0].token=token;t[0].bitmap=0;
    t[1].token=0x11110000UL;t[1].bitmap=&small;
    t[2].token=0x11110020UL;t[2].bitmap=&mono;
    ht.token=0x11110040UL;ht.bitmap=&huge;
    hm.token=0x11110060UL;hm.bitmap=&huge_mono;
    memset(ram,0xa5,sizeof(ram)); memset(expected,0xa5,sizeof(expected));
    /* 9 ordered target pairs x all 256 ROPs x six pixels. Different
     * source/dest rectangles even for identical operands. Raw DDB
     * source and destination bytes independently seeded and checked. */
    for(d=0;d<3;++d) for(s=0;s<3;++s) for(c=0;c<256;++c) {
        dm=d==2?1u:15u; pattern=d==2?1u:5u;
        for(y=0;y<2;++y) for(x=0;x<3;++x) {
            sv=init_value(s,x,y); dv=init_value(d,x+7,y+3);
            if(s) {raw_set(ram,t[s].bitmap,x,y,sv);raw_set(expected,t[s].bitmap,x,y,sv);}
            else CHECK(pal_planar_target_pixel(h,&io,&t[s],x,y,sv,13,&v));
            if(d) {raw_set(ram,t[d].bitmap,x+7,y+3,dv);raw_set(expected,t[d].bitmap,x+7,y+3,dv);}
            else CHECK(pal_planar_target_pixel(h,&io,&t[d],x+7,y+3,dv,13,&v));
        }
        CHECK(pal_planar_target_blit(h,&io,&t[d],7,3,&t[s],0,0,3,2,
                                    (unsigned long)c<<16,&pattern,&colors));
        for(y=0;y<2;++y) for(x=0;x<3;++x) {
            sv=init_value(s,x,y);dv=init_value(d,x+7,y+3);
            if(s==2 && d!=2) sv=sv?12:3;
            if(s!=2 && d==2) sv=sv==12;
            want=oracle(c,(unsigned)pattern,sv,dv,dm);
            CHECK(pal_planar_target_pixel(h,&io,&t[d],x+7,y+3,0,0,&v) && v==want);
            if(d) raw_set(expected,t[d].bitmap,x+7,y+3,want);
        }
        CHECK(!memcmp(ram[5],expected[5],65536) &&
              !memcmp(ram[6],expected[6],65536));
    }
    /* Raw INDEX4 copy into/out of huge DDB across BOTH selector
     * boundaries, odd width tail and pad bytes untouched. */
    for(y=197;y<=400;y+=199) {
        for(x=0;x<19;++x) {
            CHECK(pal_planar_target_pixel(h,&io,&t[0],x,0,(x+1)&15,13,&v));
            CHECK(pal_planar_target_pixel(h,&io,&t[0],x,1,(x+7)&15,13,&v));
            CHECK(pal_planar_target_pixel(h,&io,&t[0],x,2,(x+11)&15,13,&v));
        }
        CHECK(pal_planar_target_blit(h,&io,&ht,622,y,&t[0],0,0,19,3,0xcc0000UL,0,0));
        CHECK(pal_planar_target_blit(h,&io,&t[1],0,0,&ht,622,y,19,3,0xcc0000UL,0,0));
        for(source_y=0;source_y<3;++source_y) for(x=0;x<19;++x) {
            want=(x+(source_y==0?1:source_y==1?7:11))&15;
            raw_set(expected,&huge,622+x,y+source_y,want);
            raw_set(expected,&small,x,source_y,want);
        }
    }
    /* In-place overlap through different header tokens, across a huge
     * boundary in both axes. Snapshot expected source before copy. */
    alias=ht;alias.token+=2;
    CHECK(pal_planar_target_blit(h,&io,&ht,623,198,&alias,622,197,18,3,0xcc0000UL,0,0));
    for(y=0;y<3;++y) for(x=0;x<18;++x)
        raw_set(expected,&huge,623+x,198+y,(x+(y==0?1:y==1?7:11))&15);
    /* Huge mono transfer crosses 799-row boundary with clipping at x=0.
     * Reduction compares background, expansion maps raw mask to colors. */
    for(y=0;y<3;++y) for(x=0;x<19;++x) {
        want=(x+y)%3==0?12:7;
        raw_set(ram,&small,x,y,want);raw_set(expected,&small,x,y,want);
    }
    CHECK(pal_planar_target_blit(h,&io,&hm,620,798,&t[1],-1,0,20,3,0xcc0000UL,0,&colors));
    for(y=0;y<3;++y) for(x=0;x<19;++x)
        raw_set(expected,&huge_mono,621+x,798+y,(x+y)%3==0);
    CHECK(pal_planar_target_blit(h,&io,&ht,622,398,&hm,621,798,19,3,0xcc0000UL,0,&colors));
    for(y=0;y<3;++y) for(x=0;x<19;++x)
        raw_set(expected,&huge,622+x,398+y,(x+y)%3==0?12:3);
    CHECK(pal_planar_target_scanlr(h,&io,&ht,622,398,3,1,&found) && found==623);
    CHECK(pal_planar_target_scanlr(h,&io,&hm,621,798,0,1,&found) && found==622);
    CHECK(!memcmp(ram,expected,sizeof(ram)) && !faults);
    /* Validate all operands before any memory traffic. */
    conflict=huge; conflict.bmWidth=639;
    alias.bitmap=&conflict;
    invalid=small; invalid.bmBitsPixel=8;
    bad=t[1];bad.bitmap=&invalid;
    before=reads+writes;previous=0xdeadUL;
    CHECK(!pal_planar_target_blit(h,&io,&ht,0,0,&alias,0,0,4,4,0xcc0000UL,0,0));
    CHECK(!pal_planar_target_blit(h,&io,&t[1],0,0,&bad,0,0,4,4,0xcc0000UL,0,0));
    CHECK(!pal_planar_target_blit(h,&io,&t[1],0,0,&t[2],0,0,4,4,0xcc0000UL,0,0));
    CHECK(!pal_planar_target_blit(h,&io,&t[1],0,0,0,0,0,4,4,0xf00000UL,0,0));
    colors.background=16;
    CHECK(!pal_planar_target_blit(h,&io,&t[1],0,0,&t[2],0,0,4,4,0xcc0000UL,0,&colors));
    colors.background=12; colors.text=16;
    CHECK(!pal_planar_target_blit(h,&io,&t[1],0,0,&t[2],0,0,4,4,0xcc0000UL,0,&colors));
    colors.text=3;
    conflict=small; conflict.bmBits+=2; alias.bitmap=&conflict;
    CHECK(!pal_planar_target_blit(h,&io,&t[1],0,0,&alias,0,0,4,4,0xcc0000UL,0,0));
    conflict.bmBits+=1024; alias.token=t[1].token;
    CHECK(!pal_planar_target_blit(h,&io,&t[1],0,0,&alias,0,0,4,4,0xcc0000UL,0,0));
    pattern=16;
    CHECK(!pal_planar_target_blit(h,&io,&t[1],0,0,0,0,0,4,4,0xf00000UL,&pattern,0));
    bad=t[1];bad.token=token;
    CHECK(!pal_planar_target_pixel(h,&io,&bad,0,0,0,0,&previous));
    bad=t[0];bad.token=token+1;
    CHECK(!pal_planar_target_pixel(h,&io,&bad,0,0,0,0,&previous));
    CHECK(previous==0xdeadUL && before==reads+writes);
    /* Source-independent op ignores even malformed source; pattern
     * independent op ignores invalid pattern. */
    CHECK(pal_planar_target_blit(h,&io,&t[1],0,0,&bad,0,0,1,1,0x550000UL,&pattern,0));
    CHECK(pal_planar_target_pixel(h,&io,&t[1],0,0,0,0,&v) && v==3);
    raw_set(expected,&small,0,0,3);
    CHECK(!memcmp(ram,expected,sizeof(ram)) && !faults);
    puts("PASS: staged target routing, 13824 ROP3 pixels, raw DDB/mono selector crossings, clipping, alias and refusal guards");
    return 0;
}
