#include "rg_gdi_blit.h"
#include "rg_gdi_output.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define W 13
#define H 11
#define CAP 640
static rg_u8 read_byte(void *ctx, rg_offset off)
{ assert(off<CAP); return ((rg_u8 *)ctx)[off]; }
static void write_byte(void *ctx,rg_offset off,rg_u8 v)
{ assert(off<CAP); ((rg_u8 *)ctx)[off]=v; }
static rg_pixel oracle(unsigned code,rg_pixel p,rg_pixel s,rg_pixel d,rg_pixel mask)
{
    unsigned b,idx;
    rg_pixel v=0,bit;
    for(b=0;b<32u;++b) {
        bit=1UL<<b;
        idx=(p&bit?4u:0u)+(s&bit?2u:0u)+(d&bit?1u:0u);
        if(code&(1u<<idx)) v|=bit;
    }
    return v&mask;
}
static rg_pixel sample(unsigned x,unsigned y,unsigned salt,rg_pixel mask)
{
    return ((0x9e3779b9UL*(x+1u)+0x1234abcdUL*(y+1u)) ^
             (0xfedcba98UL*salt))&mask;
}
static void verify(RG_Device *d,const rg_u8 *actual,const rg_u8 *expected)
{
    (void)d;
    assert(!memcmp(actual,expected,CAP));
}
int main(void)
{
    rg_u8 dst[CAP],src[CAP],expected[CAP],seed[CAP];
    RG_Device d,s,e;
    RG_VramOps cb;
    RG_Brush brush,bad;
    rg_pixel tile[64],original[64],mask,p,sv,dv;
    RG_Rect rect={-1,1,12,10},clip={2,2,11,9};
    unsigned f,mode,code,i,x,y,variant;
    int sx,sy,dx,dy,xx,yy,uses;
    rg_offset stride;
    unsigned long n=0,g=0;
    cb.read_byte=read_byte; cb.write_byte=write_byte;
    for(f=RG_FMT_INDEX1;f<=RG_FMT_ARGB8888;++f) {
        RG_PixelFormat fmt=(RG_PixelFormat)f;
        const RG_PixelOps *ops=rg_pixel_ops_for_format(fmt);
        mask=ops->mask; stride=rg_min_stride(fmt,W)+3;
        assert(stride*H<CAP);
        for(i=0;i<64u;++i) original[i]=tile[i]=sample(i%8u,i/8u,3u,mask);
        assert(rg_brush_realize_pattern_physical(fmt,tile,11,13,&brush));
        assert(rg_brush_valid_for_format(&brush,fmt));
        memset(tile,0,sizeof(tile)); /* realization owns the data */
        assert(brush.phase_x==3u && brush.phase_y==5u);
        for(mode=0;mode<2u;++mode) {
            memset(seed,0xa5,CAP); memset(src,0x5a,CAP);
            assert(rg_init(&e,seed,W,H,stride,CAP,fmt));
            assert(rg_init(&s,src,W,H,stride,CAP,fmt));
            for(y=0;y<H;++y) for(x=0;x<W;++x) {
                assert(rg_put_pixel(&e,x,y,sample(x,y,1,mask)));
                assert(rg_put_pixel(&s,x,y,sample(x,y,2,mask)));
            }
            if(mode) assert(rg_init_vram(&d,W,H,stride,CAP,fmt,cb,dst));
            else assert(rg_init(&d,dst,W,H,stride,CAP,fmt));
            assert(rg_init(&e,expected,W,H,stride,CAP,fmt));
            for(code=0;code<256u;++code) for(variant=0;variant<5u;++variant) {
                uses=(code&0x33u)!=((code>>2)&0x33u);
                dx=2;dy=2;sx=0;sy=0;
                if(variant==1u) { dx=2;dy=0;sx=0;sy=0; }
                if(variant==2u) { dx=0;dy=0;sx=2;sy=2; }
                if(variant==3u) { dx=-2;dy=1;sx=1;sy=-1; }
                if(variant==4u) { dx=0;dy=1;sx=2;sy=0; }
                memcpy(dst,seed,CAP); memcpy(expected,seed,CAP);
                for(yy=0;yy<9;++yy) for(xx=0;xx<11;++xx) {
                    int tx=dx+xx,ty=dy+yy,fx=sx+xx,fy=sy+yy;
                    if(tx<0||ty<0||tx>=W||ty>=H) continue;
                    if(uses&&(fx<0||fy<0||fx>=W||fy>=H)) continue;
                    p=original[((ty+5)&7)*8+((tx+3)&7)];
                    dv=sample(tx,ty,1,mask);
                    sv=uses?sample(fx,fy,variant==0u||variant==3u?2u:1u,mask):0;
                    assert(rg_put_pixel(&e,tx,ty,oracle(code,p,sv,dv,mask)));
                }
                assert(rg_gdi_blit_tile(&d,uses?(variant==0u||variant==3u?&s:&d):0,
                        dx,dy,sx,sy,11,9,(unsigned long)code<<16,&brush,0,0));
                verify(&d,dst,expected); ++n;
            }
            for(code=0;code<16u;++code) for(variant=0;variant<2u;++variant) {
                memcpy(dst,seed,CAP); memcpy(expected,seed,CAP);
                for(y=2;y<9;++y) for(x=2;x<11;++x) {
                    if(variant && y!=5u) continue;
                    p=original[((y+5)&7)*8+((x+3)&7)];
                    assert(rg_put_pixel(&e,x,y,oracle(code|(code<<4),0,p,
                             sample(x,y,1,mask),mask)));
                }
                if(variant) assert(rg_gdi_output_scanline(&d,5,-1,12,&clip,0,&brush,code+1u,1));
                else assert(rg_gdi_output_rectangle(&d,rect,&clip,0,&brush,code+1u,2));
                verify(&d,dst,expected); ++g;
            }
            bad=brush; bad.pattern_depth=3;
            memcpy(dst,seed,CAP);
            assert(!rg_gdi_blit_tile(&d,0,0,0,0,0,2,2,0xf00000UL,&bad,0,0));
            assert(!rg_gdi_output_rectangle(&d,rect,&clip,0,&bad,13,2));
            verify(&d,dst,seed);
            if(mask<0xffffffffUL) {
                bad=brush; bad.tile[63]=(RG_PhysicalColor)(mask+1UL);
                assert(!rg_gdi_blit_tile(&d,0,0,0,0,0,2,2,0xf00000UL,&bad,0,0));
                assert(!rg_gdi_output_rectangle(&d,rect,&clip,0,&bad,13,2));
                verify(&d,dst,seed);
                memcpy(tile,original,sizeof(tile)); tile[63]=mask+1UL;
                bad=brush;
                assert(!rg_brush_realize_pattern_physical(fmt,tile,0,0,&bad));
                assert(!memcmp(&bad,&brush,sizeof(bad)));
            }
        }
    }
    printf("PASS: %lu full-width tiled ROP3 and %lu geometry cases across ten formats, flat/callback storage, clipping, overlap and padding\n",n,g);
    return 0;
}
