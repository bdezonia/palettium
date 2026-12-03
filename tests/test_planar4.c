#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "planar4.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"FAIL planar4:%d %s\n",__LINE__,#x); exit(1); } } while (0)
#define PLANE 65536UL
static rg_u8 raw[4][PLANE];
static rg_u8 flat[PLANE*4UL];
static unsigned long bound;
static rg_u8 read_plane(void *cookie,unsigned plane,unsigned addr)
{
    (void)cookie;
    CHECK(plane<4 && (unsigned long)addr<bound);
    return raw[plane][addr];
}
static void write_plane(void *cookie,unsigned plane,unsigned addr,rg_u8 value)
{
    (void)cookie;
    CHECK(plane<4 && (unsigned long)addr<bound);
    raw[plane][addr]=value;
}
static rg_u8 pattern(rg_offset p)
{
    return (rg_u8)(p^(p>>8)^(p>>16)*29UL);
}
/* Independent per-pixel bit oracle, not the adapter's pair masks. */
static void compare(unsigned width,unsigned height)
{
    unsigned x,y,i;
    for (y=0;y<height;++y)
        for (x=0;x<width;++x) {
            rg_offset pixel=(rg_offset)y*width+x;
            unsigned v=(flat[pixel/2UL] >> ((x&1u)?0u:4u))&15u;
            unsigned actual=0;
            for (i=0;i<4u;++i)
                if (raw[i][pixel/8UL]&(128u>>(x&7u))) actual|=1u<<i;
            CHECK(actual==v);
        }
    for (i=0;i<4;++i) {
        rg_offset p;
        for (p=bound;p<PLANE;++p) CHECK(raw[i][p]==0xa5u);
    }
}
static void exercise(unsigned width,unsigned height)
{
    PAL_Planar4 p;
    RG_Device dev, ref;
    rg_offset n,j;
    unsigned i;
    bound=(rg_offset)(width/8u)*height;
    memset(raw,0xa5,sizeof(raw));
    memset(flat,0,sizeof(flat));
    n=bound*4UL;
    CHECK(pal_planar4_bind(&p,&dev,width,height,0,read_plane,write_plane));
    CHECK(dev.surface.stride==width/2u && dev.surface.capacity==n &&
          dev.surface.format==RG_FMT_INDEX4 && !dev.surface.pixels);
    CHECK(rg_init(&ref,flat,width,height,width/2u,n,RG_FMT_INDEX4));
    for (j=0;j<n;++j) {
        flat[j]=pattern(j);
        rg_write_byte(&dev,j,flat[j]);
    }
    compare(width,height);
    for (j=0;j<n;++j) CHECK(rg_read_byte(&dev,j)==flat[j]);
    /* Compare neighboring-bit preservation and actual shared operations. */
    rg_software_pixel(&dev,1,0,3); rg_software_pixel(&ref,1,0,3);
    rg_software_fill(&dev,3,1,19,19,12); rg_software_fill(&ref,3,1,19,19,12);
    rg_software_line(&dev,0,0,(int)width-1,(int)height-1,5);
    rg_software_line(&ref,0,0,(int)width-1,(int)height-1,5);
    for (i=0;i<16;++i) {
        rg_software_blit(&dev,&dev,7,8,3,4,31,30,i);
        rg_software_blit(&ref,&ref,7,8,3,4,31,30,i);
    }
    compare(width,height);
    for (j=0;j<n;++j) CHECK(rg_read_byte(&dev,j)==flat[j]);
    rg_write_byte(&dev,n,0);
    CHECK(rg_read_byte(&dev,n)==0);
    compare(width,height);
}
int main(void)
{
    PAL_Planar4 p;
    RG_Device dev;
    CHECK(!pal_planar4_bind(&p,&dev,641,480,0,read_plane,write_plane));
    CHECK(!pal_planar4_bind(&p,&dev,1024,768,0,read_plane,write_plane));
    CHECK(!pal_planar4_bind(&p,&dev,640,480,0,0,write_plane));
    CHECK(!pal_planar4_bind(&p,&dev,640,480,0,read_plane,0));
    exercise(640,480);
    exercise(800,600);
    exercise(1024,512); /* Exactly 65536 plane bytes, last address FFFFh. */
    puts("PASS: planar INDEX4 bridge, independent full-plane oracle, 16 ROPs, padding/bounds and exact 64KiB aperture");
    return 0;
}
