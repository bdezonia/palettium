#include <stdio.h>
#include <string.h>
#include "pal_display_format.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL display format:%d %s\n",__LINE__,#x); return 1; } } while (0)
static unsigned long rgb(const RG_RGBA *c)
{
    return c->red|((unsigned long)c->green<<8)|((unsigned long)c->blue<<16);
}
static unsigned nearest(const RG_RGBA *table,unsigned r,unsigned g,unsigned b)
{
    unsigned i,best=0;
    unsigned long dist,best_dist=~0UL;
    for (i=0;i<16;++i) {
        long dr=(long)r-table[i].red, dg=(long)g-table[i].green;
        long db=(long)b-table[i].blue;
        dist=(unsigned long)(dr*dr+dg*dg+db*db);
        if (dist<best_dist) { best_dist=dist; best=i; }
    }
    return best;
}
static void make_table(RG_RGBA *entries,int second)
{
    unsigned i;
    /* Two deliberately different actual-provider tables. Both in raw
     * plane index order, one resembles VGA BIOS defaults, the other
     * Windows-style RGB values; no hard-coded table in the DDI policy. */
    for (i=0;i<16u;++i) {
        unsigned lo=second?128u:170u, hi=255u;
        unsigned base=(i&8u)?(second?128u:85u):0u;
        unsigned on=(i&8u)?hi:lo;
        entries[i].red=(rg_u8)((i&4u)?on:base);
        entries[i].green=(rg_u8)((i&2u)?on:base);
        entries[i].blue=(rg_u8)((i&1u)?on:base);
        entries[i].alpha=255u;
    }
    /* Ensure unique gray entries, plus BIOS brown in first table. */
    entries[7].red=entries[7].green=entries[7].blue=second?192u:170u;
    if (!second) entries[6].green=85u;
}
int main(void)
{
    PAL_GDIINFO info,old;
    const PAL_DisplayFormat *f;
    RG_RGBA entries[16];
    RG_ColorTable table;
    RG_ColorModel model;
    unsigned i,r,g,b,pass,want;
    rg_pixel logical,physical;
    f=pal_display_format(PAL_DISPLAY_INDEX8);
    CHECK(f && f->renderer_format==RG_FMT_INDEX8 && f->ddi_planes==1 &&
          f->ddi_bits_pixel==8 && f->color_count==256 && f->system_palette);
    f=pal_display_format(PAL_DISPLAY_PLANAR16);
    CHECK(f && f->renderer_format==RG_FMT_INDEX4 && f->ddi_planes==4 &&
          f->ddi_bits_pixel==1 && f->color_count==16 && !f->system_palette);
    CHECK(!pal_display_format((PAL_DisplayProfile)0));
    CHECK(pal_win31_make_candidate(&old,640,480,20));
    CHECK(pal_display_candidate(&info,PAL_DISPLAY_INDEX8,640,480,20));
    CHECK(!memcmp(&info,&old,sizeof(info)));
    CHECK(pal_display_candidate(&info,PAL_DISPLAY_PLANAR16,640,480,20));
    CHECK(info.dpHorzRes==640 && info.dpVertRes==480 &&
          info.dpBitsPixel==1 && info.dpPlanes==4 && info.dpNumColors==16 &&
          info.dpNumPens==16 && info.dpNumBrushes==16);
    CHECK(info.dpPalColors==0 && info.dpPalReserved==0 && info.dpPalResolution==0);
    CHECK(!(info.dpRaster&PAL_RC_PALETTE) && (info.dpRaster&PAL_RC_DI_BITMAP));
    CHECK(info.dpRaster==(PAL_RC_BITBLT|PAL_RC_BITMAP64|PAL_RC_GDI20_OUTPUT|PAL_RC_DI_BITMAP));
    old=info;
    CHECK(!pal_display_candidate(&info,(PAL_DisplayProfile)0,640,480,20));
    CHECK(!memcmp(&info,&old,sizeof(info)));
    table.entries=entries;
    table.count=16;
    for (pass=0;pass<2;++pass) {
        make_table(entries,pass!=0);
        CHECK(pal_fixed16_model(&model,&table));
        for (i=0;i<16;++i) {
            CHECK(pal_fixed16_from_pixel(&model,i,&logical) && logical==rgb(&entries[i]));
            CHECK(pal_fixed16_to_pixel(&model,logical,&logical,&physical));
            CHECK(physical==i && logical==rgb(&entries[i]));
        }
        /* Independent brute-force nearest oracle across 4096 RGB points. */
        for (r=0;r<=255;r+=17)
            for (g=0;g<=255;g+=17)
                for (b=0;b<=255;b+=17) {
                    want=nearest(entries,r,g,b);
                    CHECK(pal_fixed16_to_pixel(&model,(rg_pixel)r|((rg_pixel)g<<8)|
                          ((rg_pixel)b<<16),&logical,&physical));
                    CHECK(physical==want && logical==rgb(&entries[want]));
                }
        logical=0x123456UL; physical=0x123UL;
        CHECK(!pal_fixed16_to_pixel(&model,0xff000001UL,&logical,&physical));
        CHECK(logical==0x123456UL && physical==0x123UL);
        CHECK(!pal_fixed16_from_pixel(&model,16UL,&logical));
        CHECK(logical==0x123456UL);
    }
    table.count=15;
    CHECK(!pal_fixed16_model(&model,&table));
    puts("PASS: staged Win16 display format policy, identical INDEX8 candidate, planar 1x4 capability and fixed16 color oracle (8192 samples)");
    return 0;
}
