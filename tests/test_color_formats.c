#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "rg_color.h"

static unsigned long comparisons;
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
static int equal(RG_RGBA a,RG_RGBA b)
{
    return a.red==b.red && a.green==b.green && a.blue==b.blue && a.alpha==b.alpha;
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
static int invalid_match(const void *ctx,const RG_RGBA *c,rg_pixel *p)
{
    (void)ctx; (void)c; *p=256UL; return 1;
}
static int failed_lookup(const void *ctx,rg_pixel p,RG_RGBA *c)
{
    (void)ctx; (void)p; c->red=12; return 0;
}
int main(void)
{
    RG_ColorModel models[10], other, saved;
    RG_RGBA entries[256], reversed[256], c, expect, guard={1,2,3,4};
    RG_ColorTable tables[4], rev, bad;
    rg_pixel p,q,limit,actual;
    unsigned i,j,k;
    unsigned long seed=1234567UL;
    static const unsigned counts[4]={2,4,16,256};
    for(i=0;i<256u;++i) {
        entries[i].red=(rg_u8)i; entries[i].green=(rg_u8)(255u-i);
        entries[i].blue=(rg_u8)(i^0x5au); entries[i].alpha=3;
    }
    for(i=0;i<256u;++i) reversed[i]=entries[255u-i];
    for(i=0;i<4u;++i) {
        tables[i].entries=entries; tables[i].count=counts[i];
        assert(rg_color_model_table(&models[i],(RG_PixelFormat)(i+1u),&tables[i]));
    }
    assert(rg_color_model_init(&models[4],RG_FMT_INDEX16,0,lookup16,match16));
    for(i=5;i<10u;++i) assert(rg_color_model_init(&models[i],(RG_PixelFormat)(i+1u),0,0,0));
    /* Exhaust every 16-bit storage value, including the RGB555 pad bit. */
    for(i=5;i<=6u;++i) for(p=0;p<65536UL;++p) {
        expect=ref_decode(models[i].format,p);
        assert(rg_color_decode(&models[i],p,&c) && equal(c,expect));
        for(j=5;j<10u;++j) {
            assert(rg_color_translate(&models[i],&models[j],p,&q));
            assert(q==ref_encode(models[j].format,expect)); ++comparisons;
        }
    }
    /* Direct 24/32 bit colors: all channel extremes plus random words. */
    for(i=7;i<10u;++i) for(k=0;k<4096u;++k) {
        seed=(1664525UL*seed+1013904223UL)&0xffffffffUL;
        p=seed&models[i].mask;
        if(k==0) p=0;
        if(k==1) p=models[i].mask;
        expect=ref_decode(models[i].format,p);
        assert(rg_color_decode(&models[i],p,&c) && equal(c,expect));
        for(j=5;j<10u;++j) {
            assert(rg_color_translate(&models[i],&models[j],p,&q));
            assert(q==ref_encode(models[j].format,expect)); ++comparisons;
        }
    }
    /* All indexed inputs, including 65535; indexed alpha is always opaque. */
    for(i=0;i<5u;++i) {
        limit=models[i].mask;
        for(p=0;p<=limit;++p) {
            expect=i==4u?ref_decode(RG_FMT_RGB565,p):entries[(unsigned)p];
            expect.alpha=255;
            assert(rg_color_decode(&models[i],p,&c) && equal(c,expect));
            assert(rg_color_encode(&models[i],&c,&q) && q==p);
            for(j=5;j<10u;++j) {
                assert(rg_color_translate(&models[i],&models[j],p,&q));
                assert(q==ref_encode(models[j].format,expect)); ++comparisons;
            }
        }
    }
    /* All 100 model pairs, independent nearest palette reference. */
    for(i=0;i<10u;++i) for(j=0;j<10u;++j) for(k=0;k<64u;++k) {
        unsigned z, best_index=0;
        long dr,dg,db,dist,best=200000L;
        seed=(1664525UL*seed+1013904223UL)&0xffffffffUL;
        p=seed&models[i].mask;
        if(i<4u) { expect=entries[(unsigned)p]; expect.alpha=255; }
        else expect=ref_decode(i==4u?RG_FMT_RGB565:models[i].format,p);
        if(j<4u) {
            for(z=0;z<counts[j];++z) {
                dr=(long)expect.red-entries[z].red;
                dg=(long)expect.green-entries[z].green;
                db=(long)expect.blue-entries[z].blue;
                dist=dr*dr+dg*dg+db*db;
                if(dist<best) { best=dist; best_index=z; }
            }
            q=best_index;
        } else q=ref_encode(j==4u?RG_FMT_RGB565:models[j].format,expect);
        assert(rg_color_translate(&models[i],&models[j],p,&actual) && actual==q);
        ++comparisons;
    }
    rev.entries=reversed; rev.count=256;
    assert(rg_color_model_table(&other,RG_FMT_INDEX8,&rev));
    for(p=0;p<256UL;++p) {
        assert(rg_color_translate(&models[3],&other,p,&q) && q==255UL-p);
        ++comparisons;
    }
    /* Reinitializing another model does not alter the original model. */
    saved=other;
    bad.entries=entries; bad.count=17;
    assert(!rg_color_model_table(&other,RG_FMT_INDEX4,&bad));
    assert(other.context==saved.context && other.format==saved.format);
    assert(!rg_color_model_init(&other,RG_FMT_INDEX8,0,0,0));
    assert(!rg_color_model_init(&other,RG_FMT_RGB565,0,lookup16,match16));
    assert(!rg_color_model_init(&other,(RG_PixelFormat)999,0,0,0));
    assert(rg_color_translate(&models[3],&other,42,&q) && q==213);
    /* Duplicate palette entries: choose lowest index; partial palette fail. */
    reversed[0]=entries[0]; reversed[1]=entries[0]; rev.count=2;
    assert(rg_color_model_table(&other,RG_FMT_INDEX4,&rev));
    assert(rg_color_encode(&other,&entries[0],&q) && q==0);
    c=guard; assert(!rg_color_decode(&other,2,&c) && equal(c,guard));
    q=123456UL; assert(!rg_color_translate(&other,&models[9],2,&q) && q==123456UL);
    assert(!rg_color_decode(&models[0],2,&c) && equal(c,guard));
    assert(rg_color_model_init(&other,RG_FMT_INDEX8,0,failed_lookup,invalid_match));
    assert(!rg_color_decode(&other,0,&c) && equal(c,guard));
    assert(!rg_color_encode(&other,&guard,&q) && q==123456UL);
    printf("PASS: %lu explicit color translations; all ten formats, 100 pairs, palette ownership, exhaustive 16-bit words, alpha/padding and failure atomicity\n",comparisons);
    return 0;
}
