#include <stdio.h>
#include <string.h>
#include "pal_planar_bitmap.h"

#define CHECK(e) do { if (!(e)) { \
    fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#e); return 1; \
} } while (0)

#define BANKS 4
static rg_u8 mem[BANKS][65536];
static rg_u8 expected[BANKS][65536];
typedef struct Sim {
    unsigned base, inc, banks;
    unsigned long faults,reads,writes;
} Sim;

static rg_u8 read_byte(void *v, PAL_U16 sel, PAL_U16 off)
{
    Sim *s=(Sim *)v;
    if (sel<s->base || (sel-s->base)%s->inc ||
        (sel-s->base)/s->inc>=s->banks) {
        ++s->faults; return 0;
    }
    ++s->reads; return mem[(sel-s->base)/s->inc][off];
}
static void write_byte(void *v, PAL_U16 sel, PAL_U16 off, rg_u8 val)
{
    Sim *s=(Sim *)v;
    if (sel<s->base || (sel-s->base)%s->inc ||
        (sel-s->base)/s->inc>=s->banks) {
        ++s->faults; return;
    }
    ++s->writes; mem[(sel-s->base)/s->inc][off]=val;
}

static void header(PAL_BITMAP16 *b, unsigned w, unsigned h,
                   unsigned stride, unsigned base, unsigned offset,
                   unsigned scans, unsigned inc)
{
    memset(b,0,sizeof(*b));
    b->bmWidth=(PAL_S16)w; b->bmHeight=(PAL_S16)h;
    b->bmWidthBytes=(PAL_S16)stride; b->bmPlanes=4; b->bmBitsPixel=1;
    b->bmBits=((PAL_U32)base<<16)|offset;
    b->bmWidthPlanes=(PAL_U32)stride*h;
    b->bmSegmentIndex=(PAL_S16)inc; b->bmScanSegment=(PAL_S16)scans;
    if (inc) b->bmFillBytes=(PAL_S16)(65536UL-4UL*stride*scans);
}

/* Independent physical pixel oracle: build actual plane byte locations
 * from the reference layout by walking complete raster rows.
 * No adapter calls used to construct expected bytes. */
static unsigned long starts[4][500];
static int run(unsigned width, unsigned height, unsigned pitch,
               unsigned offset, unsigned scans, unsigned inc)
{
    PAL_BITMAP16 b;
    PAL_PlanarBitmap p;
    RG_Device d;
    Sim sim;
    unsigned x,y,i,j,bank;
    unsigned long off, n=0;
    PAL_U16 sel, within;
    rg_pixel actual;
    header(&b,width,height,pitch,0x1234u,offset,scans,inc);
    sim.base=0x1234; sim.inc=inc?inc:8;
    sim.banks=scans?(height+scans-1u)/scans:1;
    sim.faults=sim.reads=sim.writes=0;
    memset(mem,0xa5,sizeof(mem));
    memset(expected,0xa5,sizeof(expected));
    if (!scans) {
        off=offset;
        for(y=0;y<height;++y)
            for(i=0;i<4u;++i) {
                starts[i][y]=off; off+=pitch;
            }
    } else {
        off=0;
        for(y=0;y<height;++y) {
            if (y%scans==0u) off=(unsigned long)(y/scans)*65536UL;
            for(i=0;i<4u;++i) {
                starts[i][y]=off; off+=pitch;
            }
        }
    }
    CHECK(pal_planar_ddb_bind(&p,&d,&b,&sim,read_byte,write_byte));
    CHECK(!pal_ddi_memory_bitmap_ok(&b)); /* live adapter unchanged */
    CHECK(d.surface.format==RG_FMT_INDEX4);
    for(y=0;y<height;++y) for(i=0;i<4u;++i) for(j=0;j<pitch;++j) {
        off=starts[i][y]+j;
        CHECK(pal_planar_ddb_address(&p,i,y,j,&sel,&within));
        CHECK(sel==sim.base+(off/65536UL)*sim.inc);
        CHECK(within==off%65536UL);
        ++n;
    }
    CHECK(!pal_planar_ddb_address(&p,4,0,0,&sel,&within));
    CHECK(!pal_planar_ddb_address(&p,0,height,0,&sel,&within));
    CHECK(!pal_planar_ddb_address(&p,0,0,pitch,&sel,&within));
    sim.reads=sim.writes=0;
    for(y=0;y<height;++y) for(x=0;x<width;++x) {
        unsigned val=(x+3u*y+(x>>3))&15u;
        unsigned mask=128u>>(x%8u);
        for(i=0;i<4u;++i) {
            off=starts[i][y]+x/8u; bank=(unsigned)(off/65536UL);
            expected[bank][off%65536UL]=(rg_u8)
                ((expected[bank][off%65536UL]&~mask)|
                 ((val&(1u<<i))?mask:0u));
        }
        CHECK(rg_put_pixel(&d,(int)x,(int)y,val));
    }
    CHECK(memcmp(mem,expected,sizeof(mem))==0);
    CHECK(sim.reads==4UL*width*height); /* one plane read, not two */
    /* Reverse traversal from independently constructed raw bytes. */
    memcpy(mem,expected,sizeof(mem));
    for(y=height;y>0;--y) for(x=width;x>0;--x) {
        CHECK(rg_get_pixel(&d,(int)x-1,(int)y-1,&actual));
        CHECK(actual==((x-1u+3u*(y-1u)+((x-1u)>>3))&15u));
    }
    /* Independent packed stream oracle across row and selector
     * boundaries. Rewrite the same stream over poisoned raw VRAM,
     * checking all physical plane, tail and padding bytes. */
    {
        rg_u8 buf[127],want[127];
        rg_offset at=0;
        unsigned take,k,px,py,hi,lo;
        CHECK(d.read_block && d.write_block);
        while(at<d.surface.capacity) {
            take=d.surface.capacity-at>sizeof(buf)?sizeof(buf):(unsigned)(d.surface.capacity-at);
            for(k=0;k<take;++k) {
                py=(unsigned)((at+k)/d.surface.stride);
                px=2u*(unsigned)((at+k)%d.surface.stride);
                hi=(px+3u*py+(px>>3))&15u;
                ++px;
                lo=px<width?(px+3u*py+(px>>3))&15u:0u;
                want[k]=(rg_u8)((hi<<4)|lo);
            }
            d.read_block(d.vram_context,at,buf,take);
            CHECK(!memcmp(buf,want,take));
            at+=take;
        }
        memset(mem,0xa5,sizeof(mem));
        for(at=0;at<d.surface.capacity;at+=take) {
            take=d.surface.capacity-at>sizeof(want)?sizeof(want):(unsigned)(d.surface.capacity-at);
            for(k=0;k<take;++k) {
                py=(unsigned)((at+k)/d.surface.stride);
                px=2u*(unsigned)((at+k)%d.surface.stride);
                hi=(px+3u*py+(px>>3))&15u;
                ++px;
                lo=px<width?(px+3u*py+(px>>3))&15u:0u;
                want[k]=(rg_u8)((hi<<4)|lo);
            }
            d.write_block(d.vram_context,at,want,take);
        }
        CHECK(!memcmp(mem,expected,sizeof(mem)));
        memset(buf,0x5a,sizeof(buf));
        d.read_block(d.vram_context,d.surface.capacity-1UL,buf,2u);
        CHECK(buf[0]==0x5a && buf[1]==0x5a);
        d.write_block(d.vram_context,d.surface.capacity-1UL,buf,2u);
        CHECK(!memcmp(mem,expected,sizeof(mem)));
    }
    CHECK(!sim.faults);
    if(width&1u) {
        CHECK((rg_read_byte(&d,d.surface.stride-1UL)&15u)==0);
        /* Raw byte operations must also preserve the physical tail. */
        rg_write_byte(&d,d.surface.stride-1UL,0xffu);
        CHECK(rg_read_byte(&d,d.surface.stride-1UL)==0xf0u);
        for(i=0;i<4u;++i) {
            off=starts[i][0]+(width-1u)/8u;
            bank=(unsigned)(off/65536UL);
            expected[bank][off%65536UL]|=(rg_u8)(128u>>((width-1u)%8u));
        }
        CHECK(memcmp(mem,expected,sizeof(mem))==0);
    }
    printf("PASS: planar DDB %ux%u pitch %u scans %u: %lu raw addresses, pixels and untouched padding\n",
           width,height,pitch,scans,n);
    return 0;
}
int main(void)
{
    PAL_BITMAP16 b;
    PAL_PlanarBitmap p, before;
    memset(&p,0x55,sizeof(p)); before=p;
    header(&b,19,3,4,0x1234,65488,0,0);
    CHECK(pal_planar_ddb_prepare(&p,&b));
    memcpy(&before,&p,sizeof(p));
    b.bmBits+=2;
    CHECK(!pal_planar_ddb_prepare(&p,&b));
    CHECK(memcmp(&p,&before,sizeof(p))==0);
    b.bmBits-=2;
    ++b.bmWidthPlanes;
    CHECK(!pal_planar_ddb_prepare(&p,&b));
    b.bmWidthPlanes--;
    b.bmPlanes=1; b.bmBitsPixel=4;
    CHECK(!pal_planar_ddb_prepare(&p,&b));
    header(&b,16,8192,2,0x1234,0,0,0);
    CHECK(pal_planar_ddb_prepare(&p,&b)); /* exactly 64 KiB */
    b.bmHeight++; b.bmWidthPlanes+=2;
    CHECK(!pal_planar_ddb_prepare(&p,&b));
    header(&b,641,480,82,0x1234,0,199,8);
    CHECK(pal_planar_ddb_prepare(&p,&b));
    b.bmFillBytes++;
    CHECK(!pal_planar_ddb_prepare(&p,&b));
    header(&b,641,480,82,0x1234,0,199,4);
    CHECK(!pal_planar_ddb_prepare(&p,&b));
    header(&b,641,480,82,0xfff4,0,199,8);
    CHECK(!pal_planar_ddb_prepare(&p,&b));
    header(&b,641,480,82,0x1234,0,200,8);
    CHECK(!pal_planar_ddb_prepare(&p,&b));
    header(&b,641,480,82,0x1234,2,199,8);
    CHECK(!pal_planar_ddb_prepare(&p,&b));
    header(&b,19,3,2,0x1234,0,0,0);
    CHECK(!pal_planar_ddb_prepare(&p,&b));
    header(&b,19,3,3,0x1234,0,0,0);
    CHECK(!pal_planar_ddb_prepare(&p,&b));
    CHECK(!run(19,3,4,65488,0,0));
    CHECK(!run(32,13,8,16,0,0));
    CHECK(!run(641,480,82,0,199,8));
    CHECK(!run(640,480,80,0,204,16));
    CHECK(!run(512,400,64,0,256,8));
    puts("PASS: planar DDB malformed headers and selector boundary checks");
    return 0;
}
