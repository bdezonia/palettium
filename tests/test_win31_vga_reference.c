/* Replay the user's unmodified native PALVGA v0140 report. Public DDB
 * evidence only: not claiming private Win16 selector layout. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "pal_planar_bitmap.h"
#include "pal_display_format.h"

#define CHECK(e) do { if(!(e)) { \
    fprintf(stderr,"FAIL reference line %d: %s\n",__LINE__,#e); return 1; \
} } while(0)

static unsigned char raw[48];
static unsigned bad_access;
static rg_u8 read_byte(void *ctx,PAL_U16 selector,PAL_U16 offset)
{
    (void)ctx;
    if(selector!=0x1234 || offset>=sizeof(raw)) {++bad_access; return 0;}
    return raw[offset];
}
static void write_byte(void *ctx,PAL_U16 selector,PAL_U16 offset,rg_u8 v)
{
    (void)ctx;
    (void)selector; (void)offset; (void)v;
    ++bad_access; /* this replay must never write */
}
int main(void)
{
    static const unsigned expected_start[]={0,0,203,407,477};
    /* Independently determined from the five actual raw public dumps. */
    static const unsigned index[16]={0,4,2,6,1,5,3,8,7,12,10,14,9,13,11,15};
    unsigned long rgb[16],nearest,requested,v;
    unsigned ncolors=0,nrows=0,ndumps=0,nbytes=0,x,y,i,sy,dy;
    unsigned planes_bad=0,comparisons=0;
    int skip,consumed,complete=0,small_pass=0,huge_pass=0,valid_header=0;
    FILE *f;
    char line[1024],*s;
    PAL_U32 logical,physical,before;
    PAL_BITMAP16 b;
    PAL_PlanarBitmap p;
    RG_Device d;
    RG_ColorModel model;
    rg_pixel bg,fg,pixel;
    CHECK(pal_fixed16_model(&model,pal_vga_reference_table()));
    memset(&b,0,sizeof(b));
    b.bmWidth=19; b.bmHeight=3; b.bmWidthBytes=4;
    b.bmPlanes=4; b.bmBitsPixel=1; b.bmWidthPlanes=12;
    b.bmBits=0x12340000UL;
    CHECK(pal_planar_ddb_bind(&p,&d,&b,0,read_byte,write_byte));
    f=fopen("handoff/evidence/v0140-PALVGA.TXT","rt");
    CHECK(f);
    while(fgets(line,sizeof(line),f)) {
        if(strstr(line,"PALVGA BUILD v0140")) valid_header|=1;
        if(strstr(line,"display.drv=VGA.DRV winflags=00000C29")) valid_header|=2;
        if(strstr(line,"caps width=640 height=480 planes=4 bits=1 colors=16")) valid_header|=4;
        if(strstr(line,"SMALL PASS")) small_pass=1;
        if(strstr(line,"HUGE PASS")) huge_pass=1;
        if(strstr(line,"RESULT PASS")) complete=1;
        if(sscanf(line,"color %u request=%lx nearest=%lx",&i,&requested,&nearest)==3) {
            CHECK(i==ncolors && i<16 && requested==nearest);
            rgb[i]=requested;
            CHECK(pal_fixed16_ddi_color_info(&model,(PAL_U32)requested,&physical,&logical));
            CHECK(physical==index[i] && logical==requested);
            CHECK(pal_fixed16_ddi_color_info(&model,physical,0,&logical));
            CHECK(logical==requested);
            ++ncolors;
        }
        skip=-1;
        if(sscanf(line,"pixels y=%u source_y=%u:%n",&dy,&sy,&skip)==2) {
            CHECK(skip>=0);
            CHECK(ncolors==16 && nrows<27);
            if(nrows<3) CHECK(dy==nrows && sy==nrows);
            else {
                unsigned group=(nrows-3u)/6u+1u;
                unsigned within=(nrows-3u)%6u;
                CHECK(sy==expected_start[group]+within%3u);
                CHECK(dy==(within<3u?sy:within-3u));
            }
            s=line+skip;
            for(x=0;x<19;++x) {
                char *end;
                v=strtoul(s,&end,16);
                CHECK(end!=s);
                CHECK(v==rgb[(x+5u*sy+x/16u)&15u]);
                s=end;
            }
            ++nrows;
        }
        if(!strncmp(line,"GetBitmapBits",13)) {
            CHECK(strstr(line,"requested=48 returned=48"));
            CHECK(nbytes==0);
        }
        if(strncmp(line,"raw: ",5)) continue;
        s=line+5;
        for(i=0;i<16;++i) {
            CHECK(sscanf(s,"%lx%n",&v,&consumed)==1 && v<=255 && nbytes<48);
            raw[nbytes++]=(unsigned char)v;
            s+=consumed;
        }
        if(nbytes!=48) continue;
        CHECK(ndumps<5 && ncolors==16);
        for(y=0;y<3;++y) for(x=0;x<19;++x) {
            unsigned j=(x+5u*(expected_start[ndumps]+y)+x/16u)&15u;
            unsigned wrong=0,plane;
            CHECK(rg_get_pixel(&d,(int)x,(int)y,&pixel));
            CHECK(pixel==index[j]);
            CHECK(pal_fixed16_ddi_color_info(&model,(PAL_U32)pixel,0,&logical));
            CHECK(logical==rgb[j]);
            /* Reject v0139's small plane-sequential hypothesis with
             * the same independently derived reference mapping. */
            for(plane=0;plane<4;++plane)
                if(raw[(plane*3+y)*4+x/8]&(128u>>(x%8))) wrong|=1u<<plane;
            if(wrong!=index[j]) ++planes_bad;
            ++comparisons;
        }
        ++ndumps; nbytes=0;
    }
    fclose(f);
    CHECK(valid_header==7 && small_pass && huge_pass && complete);
    CHECK(ncolors==16 && nrows==27 && ndumps==5 && nbytes==0 &&
          comparisons==285 && planes_bad>0 && !bad_access);
    /* All fixed nibble PCOLOR pairs are legal; invalid pairs fail atomically. */
    for(i=0;i<16;++i) for(x=0;x<16;++x) {
        CHECK(pal_fixed16_draw_colors(i,x,&bg,&fg) && bg==i && fg==x);
    }
    bg=2; fg=3;
    CHECK(!pal_fixed16_draw_colors(16,0,&bg,&fg) && bg==2 && fg==3);
    CHECK(!pal_fixed16_draw_colors(0,0xff000001UL,&bg,&fg) && bg==2 && fg==3);
    logical=0x112233UL; before=physical=0x1122UL;
    CHECK(!pal_fixed16_ddi_color_info(&model,0xff000001UL,&physical,&logical));
    CHECK(logical==0x112233UL && physical==before);
    CHECK(!pal_fixed16_ddi_color_info(&model,16,0,&logical));
    CHECK(logical==0x112233UL);
    CHECK(!pal_fixed16_ddi_color_info(&model,0,&logical,&logical));
    printf("PASS: actual VGA reference: %u RGB reads, %u raw pixels, %u plane-sequential mismatches, 256 PCOLOR pairs\n",
           nrows*19u,comparisons,planes_bad);
    return 0;
}
