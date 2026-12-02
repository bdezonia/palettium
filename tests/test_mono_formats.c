/* Independent storage and truth-table oracle for mixed mono/color blits. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "rg_gdi_blit.h"

#define W 9
#define H 5
#define CAP 256
static const unsigned depths[]={1,2,4,8,16,16,16,24,32,32};
static const rg_pixel masks[]={1UL,3UL,15UL,255UL,65535UL,65535UL,
                               65535UL,0xffffffUL,0xffffffffUL,0xffffffffUL};
static rg_u8 getbyte(void *p,rg_offset i)
{ assert(i<CAP); return ((rg_u8 *)p)[i]; }
static void putbyte(void *p,rg_offset i,rg_u8 b)
{ assert(i<CAP); ((rg_u8 *)p)[i]=b; }
static unsigned stride(unsigned f)
{ return (W*depths[f]+7u)/8u+3u; }
static void store(rg_u8 *p,unsigned f,int x,int y,rg_pixel v)
{
    unsigned i,off=(unsigned)y*stride(f),bits=depths[f],shift,mask;
    if(bits<8u) {
        off+=(unsigned)x*bits/8u;
        shift=8u-bits-(unsigned)x*bits%8u;
        mask=(unsigned)masks[f]<<shift;
        p[off]=(rg_u8)((p[off]&~mask)|((unsigned)v<<shift));
    } else {
        off+=(unsigned)x*(bits/8u);
        for(i=0;i<bits/8u;++i) p[off+i]=(rg_u8)(v>>(8u*i));
    }
}
static rg_pixel initial(unsigned f,int x,int y)
{ return (0x89ab4321UL+0x1234567UL*(unsigned)x+0x9876543UL*(unsigned)y)&masks[f]; }
static rg_pixel source_pixel(unsigned f,int x,int y,rg_pixel fg,rg_pixel bg)
{
    if(f==0u) return (unsigned)(x+y)&1u;
    if((x+2*y)%3==0) return bg;
    if((x+2*y)%3==1) return fg;
    return initial(f,x,y);
}
static rg_pixel oracle(unsigned code,rg_pixel p,rg_pixel s,rg_pixel d,unsigned f)
{
    unsigned i,idx;
    rg_pixel result=0,bit;
    for(i=0;i<depths[f];++i) {
        bit=1UL<<i;
        idx=(p&bit?4u:0u)+(s&bit?2u:0u)+(d&bit?1u:0u);
        if(code&(1u<<idx)) result|=bit;
    }
    return result;
}
static int needs_source(unsigned code)
{
    unsigned i;
    for(i=0;i<8u;++i) if(!(i&2u) && ((code>>i)&1u)!=((code>>(i|2u))&1u)) return 1;
    return 0;
}
static void bind(RG_Device *d,rg_u8 *p,unsigned f,unsigned callbacks)
{
    RG_VramOps ops;
    ops.read_byte=getbyte; ops.write_byte=putbyte;
    if(callbacks) assert(rg_init_vram(d,W,H,stride(f),CAP,(RG_PixelFormat)(f+1u),ops,p));
    else assert(rg_init(d,p,W,H,stride(f),CAP,(RG_PixelFormat)(f+1u)));
}
int main(void)
{
    rg_u8 dst[CAP],src[CAP],seed[CAP],ref[CAP],src_copy[CAP];
    RG_Device d,s;
    RG_Brush brush;
    rg_pixel tile[64],fg,bg,pattern,p,v;
    unsigned f,sf,df,dir,layout,code,variant,i,uses,truth;
    int x,y,tx,ty,sx,sy;
    unsigned long cases=0,binary=0;
    for(f=1u;f<10u;++f) for(dir=0;dir<2u;++dir) {
        sf=dir?f:0u; df=dir?0u:f;
        fg=0x89abcdefUL&masks[f]; bg=0xfedcba92UL&masks[f];
        pattern=0xa55a3cc3UL&masks[df];
        for(i=0;i<64u;++i) tile[i]=(0xfedcba98UL+i*0x10203041UL)&masks[df];
        assert(rg_brush_realize_pattern_physical((RG_PixelFormat)(df+1u),tile,3,5,&brush));
        memset(seed,0xa5,CAP); memset(src,0x5a,CAP);
        for(y=0;y<H;++y) for(x=0;x<W;++x) {
            store(seed,df,x,y,initial(df,x,y));
            store(src,sf,x,y,source_pixel(sf,x,y,fg,bg));
        }
        memcpy(src_copy,src,CAP);
        for(layout=0;layout<2u;++layout) {
            bind(&d,dst,df,layout); bind(&s,src,sf,layout);
            for(variant=0;variant<3u;++variant) {
                for(i=0;i<(variant==2u?16u:256u);++i) {
                    truth=i; code=variant==2u?truth|(truth<<4):truth;
                    uses=needs_source(code)||variant==2u;
                    memcpy(dst,seed,CAP); memcpy(ref,seed,CAP);
                    /* Joint clipping: source begins above the surface;
                     * destination begins left of it. */
                    for(y=0;y<5;++y) for(x=0;x<9;++x) {
                        tx=x-1; ty=y+1; sx=x+1; sy=y-1;
                        if(tx<0||ty<0||tx>=W||ty>=H) continue;
                        if(uses&&(sx<0||sy<0||sx>=W||sy>=H)) continue;
                        v=0;
                        if(uses) {
                            v=source_pixel(sf,sx,sy,fg,bg);
                            v=dir?(v==bg?1UL:0UL):(v?bg:fg);
                        }
                        p=variant==1u?tile[((ty+5)&7)*8+((tx+3)&7)]:pattern;
                        store(ref,df,tx,ty,oracle(code,p,v,initial(df,tx,ty),df));
                    }
                    if(variant==0u) assert(rg_gdi_blit_pattern(&d,&s,-1,1,1,-1,9,5,(unsigned long)code<<16,pattern,fg,bg));
                    else if(variant==1u) assert(rg_gdi_blit_tile(&d,&s,-1,1,1,-1,9,5,(unsigned long)code<<16,&brush,fg,bg));
                    else assert(rg_gdi_blit_color(&d,&s,-1,1,1,-1,9,5,(unsigned long)code<<16,fg,bg));
                    assert(!memcmp(dst,ref,CAP)); assert(!memcmp(src,src_copy,CAP));
                    if(variant==2u) ++binary; else ++cases;
                }
            }
            if(masks[f]<0xffffffffUL) {
                memcpy(dst,seed,CAP);
                assert(!rg_gdi_blit_color(&d,&s,0,0,0,0,W,H,0xcc0000UL,fg,masks[f]+1UL));
                assert(!rg_gdi_blit_pattern(&d,&s,0,0,0,0,W,H,0xe20000UL,pattern,fg,masks[f]+1UL));
                assert(!rg_gdi_blit_tile(&d,&s,0,0,0,0,W,H,0xe20000UL,&brush,fg,masks[f]+1UL));
                if(!dir) assert(!rg_gdi_blit_color(&d,&s,0,0,0,0,W,H,0xcc0000UL,masks[f]+1UL,bg));
                assert(!memcmp(dst,seed,CAP));
            }
        }
    }
    /* Never implicitly reinterpret non-mono raw formats, even if they
     * use the same storage width. Explicit color models are required. */
    memset(dst,0x55,CAP); memcpy(seed,dst,CAP);
    bind(&d,dst,6,0); bind(&s,src,5,0);
    memset(tile,0,sizeof(tile));
    assert(rg_brush_realize_pattern_physical(RG_FMT_RGB565,tile,0,0,&brush));
    assert(!rg_gdi_blit_color(&d,&s,0,0,0,0,W,H,0xcc0000UL,0,0));
    assert(!rg_gdi_blit_pattern(&d,&s,0,0,0,0,W,H,0xe20000UL,0x1234UL,0,0));
    assert(!rg_gdi_blit_tile(&d,&s,0,0,0,0,W,H,0xe20000UL,&brush,0,0));
    assert(!memcmp(dst,seed,CAP));
    printf("PASS: %lu mono-mask solid/tiled ROP3 and %lu binary transfers; 18 directed pairs, independent byte layout, clipping, callback storage and rejection\n",cases,binary);
    return 0;
}
