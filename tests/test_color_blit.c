#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "rg_color_blit.h"


static rg_u8 expand(unsigned n,unsigned bits)
{
    /* Independent reference: concatenate high bits, not a call to pack. */
    return (rg_u8)(n*(bits==5?8u:4u)+n/(bits==5?4u:16u));
}
static RG_RGBA ref_decode(RG_PixelFormat f,rg_pixel p)
{
    RG_RGBA c;
    c.alpha=255;
    if (f==RG_FMT_RGB555) {
        c.red=expand((unsigned)(p/1024UL%32UL),5);
        c.green=expand((unsigned)(p/32UL%32UL),5);
        c.blue=expand((unsigned)(p%32UL),5);
    } else if(f==RG_FMT_RGB565) {
        c.red=expand((unsigned)(p/2048UL%32UL),5);
        c.green=expand((unsigned)(p/32UL%64UL),6);
        c.blue=expand((unsigned)(p%32UL),5);
    } else {
        c.red=(rg_u8)(p/65536UL%256UL);
        c.green=(rg_u8)(p/256UL%256UL);
        c.blue=(rg_u8)(p%256UL);
        if(f==RG_FMT_ARGB8888) c.alpha=(rg_u8)(p/16777216UL);
    }
    return c;
}
static rg_pixel ref_encode(RG_PixelFormat f,RG_RGBA c)
{
    if(f==RG_FMT_RGB555) return (rg_pixel)(c.red/8u)*1024UL+(rg_pixel)(c.green/8u)*32UL+c.blue/8u;
    if(f==RG_FMT_RGB565) return (rg_pixel)(c.red/8u)*2048UL+(rg_pixel)(c.green/4u)*32UL+c.blue/8u;
    return (f==RG_FMT_ARGB8888?(rg_pixel)c.alpha*16777216UL:0UL)+
        (rg_pixel)c.red*65536UL+(rg_pixel)c.green*256UL+c.blue;
}
/* Procedural INDEX16 palette avoids a 256KiB near-memory allocation. */
static int lookup16(const void *ctx,rg_pixel p,RG_RGBA *c)
{
    (void)ctx;
    if(p>65535UL) return 0;
    *c=ref_decode(RG_FMT_RGB565,p); return 1;
}
static int match16(const void *ctx,const RG_RGBA *c,rg_pixel *p)
{
    (void)ctx; assert(c->alpha==255); *p=ref_encode(RG_FMT_RGB565,*c); return 1;
}
static rg_pixel reference(const RG_ColorModel *s,const RG_ColorModel *d,
                          const RG_RGBA *entries,rg_pixel p)
{
    RG_RGBA c;
    unsigned i,count,best_index=0;
    long dr,dg,db,dist,best=200000L;
    if (s->format<RG_FMT_INDEX16) c=entries[(unsigned)p];
    else c=ref_decode(s->format==RG_FMT_INDEX16?RG_FMT_RGB565:s->format,p);
    if (s->format<RG_FMT_RGB555) c.alpha=255;
    if (d->format>=RG_FMT_INDEX16)
        return ref_encode(d->format==RG_FMT_INDEX16?RG_FMT_RGB565:d->format,c);
    count=1u<<rg_pixel_bits(d->format);
    for(i=0;i<count;++i) {
        dr=(long)c.red-entries[i].red; dg=(long)c.green-entries[i].green;
        db=(long)c.blue-entries[i].blue; dist=dr*dr+dg*dg+db*db;
        if(dist<best) { best=dist; best_index=i; }
    }
    return best_index;
}
static rg_pixel truth(unsigned code,rg_pixel p,rg_pixel s,rg_pixel d,rg_pixel mask)
{
    rg_pixel bit=1UL,result=0;
    unsigned i,index;
    for(i=0;i<32u;++i) {
        index=(p&bit?4u:0u)+(s&bit?2u:0u)+(d&bit?1u:0u);
        if(code&(1u<<index)) result|=bit;
        if(i!=31u) bit<<=1;
    }
    return result&mask;
}
static rg_u8 read_mem(void *ctx,rg_offset n) { return ((rg_u8 *)ctx)[n]; }
static void write_mem(void *ctx,rg_offset n,rg_u8 v) { ((rg_u8 *)ctx)[n]=v; }
int main(void)
{
    RG_ColorModel models[10],other,partial;
    RG_RGBA entries[256],reversed[256];
    RG_ColorTable tables[4],rev,small;
    RG_Device src,dst,expected;
    RG_Brush brush;
    RG_VramOps ops;
    rg_u8 a[128],b[128],e[128],before[128];
    static rg_u8 high[131080];
    rg_pixel tile[64],values[3][5],old[3][5],p,q,solid,mask;
    unsigned i,j,k,code,kind,x,y;
    unsigned long cases=0,seed=1234567UL,rop;
    rg_offset ss,ds;
    for(i=0;i<256u;++i) {
        entries[i].red=(rg_u8)i; entries[i].green=(rg_u8)(255u-i);
        entries[i].blue=(rg_u8)(i^0x5au); entries[i].alpha=255;
    }
    for(i=0;i<256u;++i) reversed[i]=entries[255u-i];
    for(i=0;i<4u;++i) {
        tables[i].entries=entries; tables[i].count=1u<<rg_pixel_bits((RG_PixelFormat)(i+1));
        assert(rg_color_model_table(&models[i],(RG_PixelFormat)(i+1),&tables[i]));
    }
    assert(rg_color_model_init(&models[4],RG_FMT_INDEX16,0,lookup16,match16));
    for(i=5;i<10u;++i) assert(rg_color_model_init(&models[i],(RG_PixelFormat)(i+1),0,0,0));
    ops.read_byte=read_mem; ops.write_byte=write_mem;
    for(i=0;i<10u;++i) for(j=0;j<10u;++j) {
        ss=rg_min_stride(models[i].format,5)+3; ds=rg_min_stride(models[j].format,5)+5;
        mask=models[j].mask;
        memset(a,0xa5,sizeof a);
        assert(rg_init(&src,a,5,3,ss,sizeof a,models[i].format));
        assert(rg_init_vram(&dst,5,3,ds,sizeof b,models[j].format,ops,b));
        assert(rg_init(&expected,e,5,3,ds,sizeof e,models[j].format));
        for(y=0;y<3;++y) for(x=0;x<5;++x) {
            seed=(1664525UL*seed+1013904223UL)&0xffffffffUL;
            values[y][x]=seed&models[i].mask;
            assert(rg_put_pixel(&src,x,y,values[y][x]));
            seed=(1664525UL*seed+1013904223UL)&0xffffffffUL;
            old[y][x]=seed&mask;
        }
        memcpy(before,a,sizeof a);
        for(k=0;k<64;++k) tile[k]=(0x13579bdfUL*(k+1u))&mask;
        assert(rg_brush_realize_pattern_physical(models[j].format,tile,3,5,&brush));
        solid=0x96abcde5UL&mask;
        for(code=0;code<256;++code) for(kind=0;kind<2;++kind) {
            memset(b,0x5a,sizeof b); memset(e,0x5a,sizeof e);
            for(y=0;y<3;++y) for(x=0;x<5;++x) {
                assert(rg_put_pixel(&dst,x,y,old[y][x]));
                assert(rg_put_pixel(&expected,x,y,old[y][x]));
            }
            /* Source-independent ROPs clip only destination. Other ROPs
             * intersect source and destination, with dx=-1, sx=1. */
            for(y=0;y<3;++y) for(x=0;x<5;++x) {
                int uses=(code&0x33u)!=((code>>2)&0x33u);
                if(x>=4 || (uses && x>=3)) continue;
                q=uses?reference(&models[i],&models[j],entries,values[y][x+2]):0;
                p=kind?tile[((y+5)&7)*8+((x+3)&7)]:solid;
                assert(rg_put_pixel(&expected,x,y,truth(code,p,q,old[y][x],mask)));
            }
            rop=(unsigned long)code<<16;
            assert(rg_color_blit(&dst,&src,-1,0,1,0,5,3,rop,solid,
                                 kind?&brush:0,&models[i],&models[j]));
            assert(!memcmp(b,e,sizeof b)); assert(!memcmp(a,before,sizeof a));
            ++cases;
        }
    }
    /* Explicit same-format translation, overlapping in either axis, at
     * offsets beyond 64KiB; original source indices must survive traversal. */
    rev.entries=reversed; rev.count=256;
    assert(rg_color_model_table(&other,RG_FMT_INDEX8,&rev));
    assert(rg_init_vram(&dst,5,3,65537UL,sizeof high,RG_FMT_INDEX8,ops,high));
    for(k=0;k<4;++k) {
        int dx=k==0?1:0, sx=k==1?1:0, dy=k==2?1:0, sy=k==3?1:0;
        int w=k<2?4:5,h=k<2?3:2;
        memset(high,0x5a,sizeof high);
        for(y=0;y<3;++y) for(x=0;x<5;++x) assert(rg_put_pixel(&dst,x,y,10*y+x));
        assert(rg_color_blit(&dst,&dst,dx,dy,sx,sy,w,h,0xcc0000UL,0,0,&models[3],&other));
        for(y=0;y<3;++y) for(x=0;x<5;++x) {
            p=10*y+x;
            if((int)x>=dx&&(int)x<dx+w&&(int)y>=dy&&(int)y<dy+h)
                p=255UL-(10UL*(y-dy+sy)+x-dx+sx);
            assert(rg_get_pixel(&dst,x,y,&q)&&p==q);
        }
        assert(high[65536]==0x5a && high[131073]==0x5a);
    }
    /* Late invalid source index: preflight must leave all destination bytes
     * unchanged. Fully clipped invalid values are not accessed. */
    small.entries=entries; small.count=2;
    assert(rg_color_model_table(&partial,RG_FMT_INDEX8,&small));
    assert(rg_init(&src,a,5,1,8,sizeof a,RG_FMT_INDEX8));
    assert(rg_init(&dst,b,5,1,24,sizeof b,RG_FMT_RGB888));
    memset(a,0,sizeof a); a[4]=2; memset(b,0xa5,sizeof b); memcpy(e,b,sizeof b);
    assert(!rg_color_blit(&dst,&src,0,0,0,0,5,1,0xcc0000UL,0,0,&partial,&models[7]));
    assert(!memcmp(b,e,sizeof b));
    assert(!rg_color_blit(&dst,&src,0,0,0,0,4,1,0xcc0000UL,0,0,&models[6],&models[7]));
    assert(!memcmp(b,e,sizeof b));
    assert(rg_color_blit(&dst,&src,0,0,0,0,4,1,0xcc0000UL,0,0,&partial,&models[7]));
    assert(rg_color_blit(&dst,0,0,0,0,0,5,1,0xf00000UL,0xabcdef,0,0,0));
    assert(rg_get_pixel(&dst,4,0,&q)&&q==0xabcdef);
    printf("PASS: %lu translated solid/tiled ROP3 blits; 100 format pairs, clipping, overlap, palette translation, callback storage, failure preflight\n",cases);
    return 0;
}
