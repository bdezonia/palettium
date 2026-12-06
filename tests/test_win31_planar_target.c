/* Integration over actual staged mode-12 screen fixture, real DDB
 * providers, independent raw plane storage and per-bit ROP oracle. */
#include <stdio.h>
#include <string.h>
#include "pal_ddi_target.h"
#include "pal_ddi_output.h"
#include "pal_planar_screen.h"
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
static const PAL_U32 rgb16[16]={
    0,0x80,0x8000,0x8080,0x800000,0x800080,0x808000,0x808080,
    0xc0c0c0,0xff,0xff00,0xffff,0xff0000,0xff00ff,0xffff00,0xffffff
};
static const unsigned bw[16]={0,0,0,0,0,0,0,1,1,0,0,1,0,1,1,1};
static unsigned tile_val(unsigned type,unsigned x,unsigned y)
{
    return (3u*x+5u*y+(x>>1))&(type==0?1u:15u);
}
static int policy_color_contract(const PAL_ObjectPolicy *m)
{
    PAL_DDIDrawMode mode;
    rg_pixel fg,bg,v,logical,physical;
    unsigned i,j,limit=(unsigned)rg_pixel_ops_for_format(m->format)->mask;
    unsigned long cases=0;
    mode.rop2=13; mode.background_mode=2;
    CHECK(pal_ddi_memory_format(m->format,1,1)==RG_FMT_INDEX1);
    CHECK(pal_ddi_memory_format(m->format,m->format==RG_FMT_INDEX4?4:1,
                                m->format==RG_FMT_INDEX4?1:8)==m->format);
    CHECK(!pal_ddi_memory_format(m->format,1,4));
    CHECK(!pal_ddi_memory_format(m->format,2,1));
    CHECK(!pal_ddi_memory_format(m->format,m->format==RG_FMT_INDEX4?1:4,
                                m->format==RG_FMT_INDEX4?8:1));
    for(i=0;i<=limit;++i) {
        unsigned want;
        mode.text=i;
        CHECK(pal_ddi_dib_color(m,m->format,(PAL_U16)i,&v) && v==i);
        if(m->format==RG_FMT_INDEX4) {
            CHECK(pal_ddi_color_info(m,m->format,rgb16[i],1,&logical,&physical) &&
                  logical==rgb16[i] && physical==i);
            CHECK(pal_ddi_color_info(m,m->format,i,0,&logical,0) &&
                  logical==rgb16[i]);
            want=bw[i];
        } else {
            const RG_Palette *p=(const RG_Palette *)m->context;
            rg_pixel old_l,old_p;
            unsigned translated;
            RG_Color rgb;
            CHECK(rg_palette_color_info(p,0xff000000UL|i,1,&old_l,&old_p));
            CHECK(pal_ddi_color_info(m,m->format,0xff000000UL|i,1,&logical,&physical)
                  && logical==old_l && physical==old_p);
            CHECK(rg_palette_color_info(p,i,0,&old_l,&old_p));
            CHECK(pal_ddi_color_info(m,m->format,i,0,&logical,0) && logical==old_l);
            CHECK(rg_palette_translate(p,i,&translated) && rg_palette_get_entry(p,translated,&rgb));
            want=((unsigned)rgb.red+rgb.green+rgb.blue>=383u);
        }
        if(i==0) want=0; /* documented DIB monochrome sentinel */
        CHECK(pal_ddi_dib_color(m,RG_FMT_INDEX1,(PAL_U16)i,&v) && v==want);
        for(j=0;j<=limit;++j) {
            unsigned df=i,db=j;
            mode.background=j;
            CHECK(pal_ddi_text_colors(m->format,m->format,&mode,&fg,&bg) &&
                  fg==i && bg==j);
            if((i<=1u||i==limit)&&(j<=1u||j==limit)) {df=i!=0;db=j!=0;}
            else {df=i==j;db=1;}
            CHECK(pal_ddi_text_colors(m->format,RG_FMT_INDEX1,&mode,&fg,&bg) &&
                  fg==df && bg==db);
            ++cases;
        }
    }
    CHECK(pal_ddi_dib_color(m,RG_FMT_INDEX1,0xffffu,&v) && v==1);
    v=77; CHECK(!pal_ddi_dib_color(m,m->format,0xffffu,&v) && v==77);
    CHECK(!pal_ddi_dib_color(m,RG_FMT_INDEX1,(PAL_U16)(limit+1u),&v) && v==77);
    fg=77;bg=78;mode.text=limit+1u;
    CHECK(!pal_ddi_text_colors(m->format,m->format,&mode,&fg,&bg) && fg==77 && bg==78);
    CHECK(pal_ddi_color_info(m,RG_FMT_INDEX1,0xffffffUL,1,&logical,&physical) &&
        logical==0xffffffUL && physical==1);
    CHECK(pal_ddi_color_info(m,RG_FMT_INDEX1,0,0,&logical,0) && logical==0);
    CHECK(!pal_ddi_color_info(m,RG_FMT_INDEX1,2,0,&logical,0) && logical==0);
    printf("PASS: common profile color contract INDEX%u, %lu text pairs, DIB tables and forward/reverse ColorInfo\n",
           rg_pixel_bits(m->format),cases);
    return 0;
}

static unsigned exclusion_calls,exclusion_bad;
static rg_u8 *exclusion_bytes;
static unsigned exclusion_size;
static long exclusion_box[4];
static void record_exclusion(RG_Device *d,long l,long t,long r,long b,
                             const RG_Rect *clip)
{
    unsigned j;
    (void)d; (void)clip;
    for(j=0;j<exclusion_size;++j) if(exclusion_bytes[j]) ++exclusion_bad;
    ++exclusion_calls;
    exclusion_box[0]=l;exclusion_box[1]=t;exclusion_box[2]=r;exclusion_box[3]=b;
}
static int output_exclusion_contract(const PAL_ObjectPolicy *m)
{
    RG_Device dev;
    RG_Pen pen;
    PAL_POINT16 pt[3];
    rg_u8 buf[64];
    rg_pixel v;
    unsigned bytes=(unsigned)rg_min_stride(m->format,8)*8u;
    memset(buf,0,sizeof(buf));
    CHECK(rg_init(&dev,buf,8,8,bytes/8u,bytes,m->format));
    CHECK(rg_pen_realize_physical(m->format,RG_PEN_SOLID,1,1,&pen));
    exclusion_bytes=buf;exclusion_size=bytes;
    exclusion_calls=exclusion_bad=0;
    pt[0].x=0;pt[0].y=1;pt[1].x=0;pt[1].y=3;pt[2].x=4;pt[2].y=3;
    CHECK(!pal_ddi_output_resolved(&dev,4,3,pt,0,&pen,0,13,2,record_exclusion));
    CHECK(!exclusion_calls && !exclusion_bad);
    pt[2].y=7;
    CHECK(pal_ddi_output_resolved(&dev,4,3,pt,0,&pen,0,13,2,record_exclusion));
    CHECK(exclusion_calls==2 && !exclusion_bad && exclusion_box[0]==4 &&
          exclusion_box[1]==1 && exclusion_box[2]==7 && exclusion_box[3]==2);
    CHECK(rg_get_pixel(&dev,0,1,&v) && v==1);
    CHECK(rg_get_pixel(&dev,3,1,&v) && v==0);
    CHECK(rg_get_pixel(&dev,6,1,&v) && v==1);
    memset(buf,0,sizeof(buf));exclusion_calls=0;
    pt[0].x=0;pt[0].y=0;pt[1].x=7;pt[1].y=0;pt[2].x=7;pt[2].y=32767;
    CHECK(pal_ddi_output_resolved(&dev,18,3,pt,0,&pen,0,13,2,record_exclusion));
    CHECK(exclusion_calls==1 && !exclusion_bad && exclusion_box[3]==32768L);
    puts("PASS: shared Output span preflight, pre-draw exclusion, exact bounds and long polyline extent");
    return 0;
}

static int object_tests(PAL_DDISession *h,const PAL_DDIMemory *io,
                         PAL_DDITarget *t,const PAL_DDITarget *ht)
{
    PAL_BITMAP16 b[2];
    PAL_DDITarget bt[2],alias;
    PAL_DDIDrawMode mode;
    PAL_LogicalPen lp;
    PAL_LogicalBrush lb;
    RG_Pen pen,rp,saved_pen;
    RG_Brush br,rb,saved,tiles[2];
    PAL_POINT16 pts[3];
    PAL_Rect16 clip;
    PAL_U32 v;
    unsigned i,j,k,d,s,c,x,y,p,sv,dv,want,ones,count;
    unsigned long before;
    memset(&lp,0,sizeof(lp));memset(&lb,0,sizeof(lb));
    CHECK(pal_ddi_draw_layout_ok() && pal_object_layout_ok());
    lp.width.x=7; lp.style=RG_PEN_INSIDEFRAME;
    for(i=0;i<16;++i) {
        lp.color=rgb16[i];
        CHECK(pal_ddi_pen_realize(&h->policy,&lp,&pen) &&
              pen.color==i && pen.style==RG_PEN_SOLID && pen.width==1);
        saved_pen=pen;
        CHECK(pal_ddi_pen_resolve(&h->policy,RG_FMT_INDEX1,&pen,&rp) &&
              rp.color==bw[i] && !memcmp(&pen,&saved_pen,sizeof(pen)));
        lb.style=RG_BRUSH_SOLID;lb.color=rgb16[i];
        CHECK(pal_ddi_brush_realize(&h->policy,&lb,3,5,&br) &&
              br.foreground==i && br.tile[0]==(PAL_SOLID_RGB_TAG|rgb16[i]));
        CHECK(pal_ddi_brush_resolve(&h->policy,RG_FMT_INDEX4,&br,0,&rb) &&
              rb.foreground==i);
    }
    lp.color=0xff000001UL;
    CHECK(!pal_ddi_pen_realize(&h->policy,&lp,&pen) &&
          !memcmp(&pen,&saved_pen,sizeof(pen)));
    lp.style=RG_PEN_NULL;
    CHECK(pal_ddi_pen_realize(&h->policy,&lp,&pen) && pen.style==RG_PEN_NULL);
    /* Verify every gray's ordered tile population, preserve RGB intent,
     * and check spatial phase on the dark-gray spray-mask case. */
    for(i=0;i<256;++i) {
        lb.color=(PAL_U32)i*0x010101UL;
        CHECK(pal_ddi_brush_realize(&h->policy,&lb,3,5,&br));
        saved=br;
        CHECK(pal_ddi_brush_resolve(&h->policy,RG_FMT_INDEX1,&br,0,&rb));
        CHECK(!memcmp(&br,&saved,sizeof(br)));
        count=(i*64u+127u)/255u;
        if(!count || count==64u)
            CHECK(rb.style==RG_BRUSH_SOLID && rb.foreground==(count==64u));
        else {
            CHECK(rb.style==RG_BRUSH_PATTERN && rb.pattern_depth==1 &&
                  rb.phase_x==5 && rb.phase_y==3);
            ones=0;
            for(j=0;j<64;++j) ones+=(unsigned)rb.tile[j];
            CHECK(ones==count);
            if(i==64) for(y=0;y<8;++y) for(x=0;x<8;++x)
                CHECK(rb.tile[y*8+x]==((x%2u==0)&&(y%2u==0)));
        }
    }
    /* All six hatches resolve physical foreground/background, never
     * logical palette tags. Hollow ignores colors. */
    lb.style=RG_BRUSH_HATCHED;lb.color=rgb16[15];lb.background=9;
    for(i=0;i<6;++i) {
        lb.hatch=(PAL_U16)i;
        CHECK(pal_ddi_brush_realize(&h->policy,&lb,0,0,&br) &&
              br.hatch==i && br.background==9);
        CHECK(pal_ddi_brush_resolve(&h->policy,RG_FMT_INDEX1,&br,0,&rb) &&
              rb.foreground==1 && rb.background==0);
    }
    saved=br; lb.background=0xff000001UL;
    CHECK(!pal_ddi_brush_realize(&h->policy,&lb,0,0,&br) &&
          !memcmp(&br,&saved,sizeof(br)));
    lb.style=RG_BRUSH_HOLLOW;lb.color=0xff000001UL;
    CHECK(pal_ddi_brush_realize(&h->policy,&lb,0,0,&br) &&
          br.style==RG_BRUSH_HOLLOW);
    /* Two physically encoded, disjoint 8x8 tiles. Capture once and
     * overwrite backing storage to prove the cache owns its pixels. */
    header(&b[0],1,8,8,2,0x4004,32,0);
    header(&b[1],4,8,8,2,0x4004,128,0);
    for(k=0;k<2;++k) {
        bt[k].token=0x77770000UL+(PAL_U32)k*32u;bt[k].bitmap=&b[k];
        for(y=0;y<8;++y) for(x=0;x<8;++x)
            raw_set(ram,&b[k],x,y,tile_val(k,x,y));
        CHECK(pal_ddi_target_tile(h,io,&bt[k],3,5,&tiles[k]));
        CHECK(tiles[k].pattern_depth==(k==0?1u:4u) &&
              tiles[k].phase_x==5 && tiles[k].phase_y==3);
        for(y=0;y<8;++y) for(x=0;x<8;++x) {
            CHECK(tiles[k].tile[y*8+x]==tile_val(k,x,y));
            raw_set(ram,&b[k],x,y,0);
            raw_set(expected,&b[k],x,y,0);
        }
    }
    mode.rop2=0;mode.background_mode=0; /* BitBlt ignores these */
    for(k=0;k<2;++k) for(d=0;d<3;++d) for(s=0;s<3;++s)
    for(c=0;c<256;++c) {
        mode.background=(d==2?1u:12u);mode.text=(d==2?0u:3u);
        saved=tiles[k];
        for(y=0;y<2;++y) for(x=0;x<3;++x) {
            sv=init_value(s,x,y);dv=init_value(d,x+7,y+3);
            if(s) {raw_set(ram,t[s].bitmap,x,y,sv);raw_set(expected,t[s].bitmap,x,y,sv);}
            else CHECK(pal_ddi_target_pixel(h,io,&t[s],x,y,sv,13,&v));
            if(d) {raw_set(ram,t[d].bitmap,x+7,y+3,dv);raw_set(expected,t[d].bitmap,x+7,y+3,dv);}
            else CHECK(pal_ddi_target_pixel(h,io,&t[d],x+7,y+3,dv,13,&v));
        }
        CHECK(pal_ddi_target_object_blit(h,io,&t[d],7,3,&t[s],0,0,3,2,
                     (unsigned long)c<<16,&tiles[k],&mode));
        CHECK(!memcmp(&tiles[k],&saved,sizeof(saved)));
        for(y=0;y<2;++y) for(x=0;x<3;++x) {
            p=tile_val(k,(x+7+5)&7u,(y+3+3)&7u);
            if(k==0) p=p?(unsigned)mode.background:(unsigned)mode.text;
            else if(d==2) p=bw[p];
            sv=init_value(s,x,y);dv=init_value(d,x+7,y+3);
            if(s==2 && d!=2) sv=sv?12:3;
            if(s!=2 && d==2) sv=sv==1;
            want=oracle(c,p,sv,dv,d==2?1:15);
            CHECK(pal_ddi_target_pixel(h,io,&t[d],x+7,y+3,0,0,&v) && v==want);
            if(d) raw_set(expected,t[d].bitmap,x+7,y+3,want);
        }
        CHECK(!memcmp(ram[bank(0x5004)],expected[bank(0x5004)],65536) &&
              !memcmp(ram[bank(0x6004)],expected[bank(0x6004)],65536));
    }
    /* Realized pen and solid brush through geometry, clipped rectangle,
     * scanline list and endpoint-excluding polyline on all targets. */
    lp.style=0;lp.color=rgb16[15];
    CHECK(pal_ddi_pen_realize(&h->policy,&lp,&pen));
    lb.style=RG_BRUSH_SOLID;lb.color=0;lb.hatch=0;
    CHECK(pal_ddi_brush_realize(&h->policy,&lb,0,0,&br));
    mode.rop2=13;mode.background_mode=2;
    clip.left=1;clip.top=1;clip.right=8;clip.bottom=6;
    for(d=0;d<3;++d) {
        for(y=0;y<7;++y) for(x=0;x<10;++x) {
            CHECK(pal_ddi_target_pixel(h,io,&t[d],x,y,1,13,&v));
            if(d) raw_set(expected,t[d].bitmap,x,y,1);
        }
        pts[0].x=0;pts[0].y=1;pts[1].x=9;pts[1].y=6;
        CHECK(pal_ddi_target_output(h,io,&t[d],6,2,pts,&clip,&pen,&br,&mode));
        for(y=1;y<6;++y) for(x=1;x<8;++x) {
            want=(y==1||y==5)?(d==2?1:15):0;
            CHECK(pal_ddi_target_pixel(h,io,&t[d],x,y,0,0,&v) && v==want);
            if(d) raw_set(expected,t[d].bitmap,x,y,want);
        }
        pts[0].y=2;pts[1].x=1;pts[1].y=3;pts[2].x=5;pts[2].y=8;
        CHECK(pal_ddi_target_output(h,io,&t[d],4,3,pts,&clip,&pen,0,&mode));
        for(x=1;x<8;++x) {
            want=(x<3||x>=5)?(d==2?1:15):0;
            CHECK(pal_ddi_target_pixel(h,io,&t[d],x,2,0,0,&v) && v==want);
            if(d) raw_set(expected,t[d].bitmap,x,2,want);
        }
        pts[0].x=1;pts[0].y=3;pts[1].x=4;pts[1].y=3;
        pts[2].x=4;pts[2].y=5;
        mode.rop2=7; /* XOR pen and destination, joint once */
        CHECK(pal_ddi_target_output(h,io,&t[d],18,3,pts,&clip,&pen,0,&mode));
        for(y=3;y<5;++y) for(x=1;x<8;++x) {
            want=((y==3&&x<=4)||(y==4&&x==4))?(d==2?1:15):0;
            CHECK(pal_ddi_target_pixel(h,io,&t[d],x,y,0,0,&v) && v==want);
            if(d) raw_set(expected,t[d].bitmap,x,y,want);
        }
        mode.rop2=13;
    }
    CHECK(!memcmp(ram,expected,sizeof(ram)) && !faults);
    /* Patterned in-place ternary transfer across a huge selector
     * boundary through a distinct identical header token. */
    for(y=0;y<5;++y) for(x=0;x<8;++x) {
        want=(3u*x+5u*y)&15u;
        raw_set(ram,ht->bitmap,620+x,197+y,want);
        raw_set(expected,ht->bitmap,620+x,197+y,want);
    }
    alias=*ht;alias.token+=2;
    CHECK(pal_ddi_target_object_blit(h,io,ht,621,198,&alias,620,197,7,4,
                                       0x960000UL,&tiles[1],0));
    for(y=0;y<4;++y) for(x=0;x<7;++x) {
        p=tile_val(1,(621+x+5)&7u,(198+y+3)&7u);
        sv=(3u*x+5u*y)&15u;dv=(3u*(x+1)+5u*(y+1))&15u;
        want=p^sv^dv;
        raw_set(expected,ht->bitmap,621+x,198+y,want);
    }
    CHECK(!memcmp(ram,expected,sizeof(ram)) && !faults);
    /* Transparent hatched output skips the non-foreground pixels. */
    lb.style=RG_BRUSH_HATCHED;lb.color=rgb16[15];lb.background=0;lb.hatch=1;
    CHECK(pal_ddi_brush_realize(&h->policy,&lb,0,0,&br));
    mode.background_mode=1;
    pts[0].y=6;pts[1].x=0;pts[1].y=10;
    CHECK(pal_ddi_target_output(h,io,&t[1],4,2,pts,0,0,&br,&mode));
    raw_set(expected,t[1].bitmap,0,6,15);raw_set(expected,t[1].bitmap,8,6,15);
    CHECK(!memcmp(ram,expected,sizeof(ram)) && !faults);
    mode.background_mode=2;
    /* Reusable dark-gray solid yields 16 white mask bits, not zero;
     * DRAWMODE is irrelevant for this already resolved dither. */
    lb.style=RG_BRUSH_SOLID;lb.color=0x404040UL;
    CHECK(pal_ddi_brush_realize(&h->policy,&lb,3,5,&br));
    CHECK(pal_ddi_target_object_blit(h,io,&t[2],0,0,0,0,0,8,7,
                                     0xf00000UL,&br,0));
    for(y=0;y<7;++y) for(x=0;x<8;++x) {
        want=((x+5)%2==0)&&((y+3)%2==0);
        CHECK(pal_ddi_target_pixel(h,io,&t[2],x,y,0,0,&v) && v==want);
        raw_set(expected,t[2].bitmap,x,y,want);
    }
    CHECK(!memcmp(ram,expected,sizeof(ram)));
    before=reads+writes;
    saved=br;rb=tiles[0];rb.tile[63]=2;
    CHECK(!pal_ddi_target_object_blit(h,io,&t[1],0,0,0,0,0,2,2,
                                      0xf00000UL,&rb,&mode));
    CHECK(!pal_ddi_target_object_blit(h,io,&t[1],0,0,0,0,0,2,2,
                                      0xf00000UL,&tiles[0],0));
    mode.background=16;
    CHECK(!pal_ddi_target_object_blit(h,io,&t[1],0,0,0,0,0,2,2,
                                      0xf00000UL,&tiles[0],&mode));
    pts[0].y=0;pts[1].x=0;pts[1].y=3;pts[2].x=5;pts[2].y=2;
    CHECK(!pal_ddi_target_output(h,io,&t[1],4,3,pts,0,&pen,&br,&mode));
    mode.rop2=17;
    CHECK(!pal_ddi_target_output(h,io,&t[1],4,2,pts,0,&pen,&br,&mode));
    CHECK(!pal_ddi_target_tile(h,io,&t[1],0,0,&br));
    CHECK(!memcmp(&br,&saved,sizeof(br)) && before==reads+writes);
    CHECK(!memcmp(ram,expected,sizeof(ram)) && !faults);
    puts("PASS: planar objects, 256 gray dither intensities, owned tiles, 27648 ROP3 pixels, clipped geometry and atomic refusal");
    return 0;
}
int test_planar_targets(PAL_DDISession *h,PAL_U32 token)
{
    PAL_BITMAP16 small,mono,huge,huge_mono,conflict,invalid;
    PAL_DDITarget t[3],alias,ht,hm,bad;
    PAL_DDIMemory io;
    PAL_DDIMaskColors colors;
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
            else CHECK(pal_ddi_target_pixel(h,&io,&t[s],x,y,sv,13,&v));
            if(d) {raw_set(ram,t[d].bitmap,x+7,y+3,dv);raw_set(expected,t[d].bitmap,x+7,y+3,dv);}
            else CHECK(pal_ddi_target_pixel(h,&io,&t[d],x+7,y+3,dv,13,&v));
        }
        CHECK(pal_ddi_target_blit(h,&io,&t[d],7,3,&t[s],0,0,3,2,
                                    (unsigned long)c<<16,&pattern,&colors));
        for(y=0;y<2;++y) for(x=0;x<3;++x) {
            sv=init_value(s,x,y);dv=init_value(d,x+7,y+3);
            if(s==2 && d!=2) sv=sv?12:3;
            if(s!=2 && d==2) sv=sv==12;
            want=oracle(c,(unsigned)pattern,sv,dv,dm);
            CHECK(pal_ddi_target_pixel(h,&io,&t[d],x+7,y+3,0,0,&v) && v==want);
            if(d) raw_set(expected,t[d].bitmap,x+7,y+3,want);
        }
        CHECK(!memcmp(ram[bank(0x5004)],expected[bank(0x5004)],65536) &&
              !memcmp(ram[bank(0x6004)],expected[bank(0x6004)],65536));
    }
    /* Raw INDEX4 copy into/out of huge DDB across BOTH selector
     * boundaries, odd width tail and pad bytes untouched. */
    for(y=197;y<=400;y+=199) {
        for(x=0;x<19;++x) {
            CHECK(pal_ddi_target_pixel(h,&io,&t[0],x,0,(x+1)&15,13,&v));
            CHECK(pal_ddi_target_pixel(h,&io,&t[0],x,1,(x+7)&15,13,&v));
            CHECK(pal_ddi_target_pixel(h,&io,&t[0],x,2,(x+11)&15,13,&v));
        }
        CHECK(pal_ddi_target_blit(h,&io,&ht,622,y,&t[0],0,0,19,3,0xcc0000UL,0,0));
        CHECK(pal_ddi_target_blit(h,&io,&t[1],0,0,&ht,622,y,19,3,0xcc0000UL,0,0));
        for(source_y=0;source_y<3;++source_y) for(x=0;x<19;++x) {
            want=(x+(source_y==0?1:source_y==1?7:11))&15;
            raw_set(expected,&huge,622+x,y+source_y,want);
            raw_set(expected,&small,x,source_y,want);
        }
    }
    /* In-place overlap through different header tokens, across a huge
     * boundary in both axes. Snapshot expected source before copy. */
    alias=ht;alias.token+=2;
    CHECK(pal_ddi_target_blit(h,&io,&ht,623,198,&alias,622,197,18,3,0xcc0000UL,0,0));
    for(y=0;y<3;++y) for(x=0;x<18;++x)
        raw_set(expected,&huge,623+x,198+y,(x+(y==0?1:y==1?7:11))&15);
    /* Huge mono transfer crosses 799-row boundary with clipping at x=0.
     * Reduction compares background, expansion maps raw mask to colors. */
    for(y=0;y<3;++y) for(x=0;x<19;++x) {
        want=(x+y)%3==0?12:7;
        raw_set(ram,&small,x,y,want);raw_set(expected,&small,x,y,want);
    }
    CHECK(pal_ddi_target_blit(h,&io,&hm,620,798,&t[1],-1,0,20,3,0xcc0000UL,0,&colors));
    for(y=0;y<3;++y) for(x=0;x<19;++x)
        raw_set(expected,&huge_mono,621+x,798+y,(x+y)%3==0);
    CHECK(pal_ddi_target_blit(h,&io,&ht,622,398,&hm,621,798,19,3,0xcc0000UL,0,&colors));
    for(y=0;y<3;++y) for(x=0;x<19;++x)
        raw_set(expected,&huge,622+x,398+y,(x+y)%3==0?12:3);
    CHECK(pal_ddi_target_scanlr(h,&io,&ht,622,398,3,1,&found) && found==623);
    CHECK(pal_ddi_target_scanlr(h,&io,&hm,621,798,0,1,&found) && found==622);
    CHECK(!memcmp(ram,expected,sizeof(ram)) && !faults);
    /* Cross the 128-byte work chunk in both horizontal directions.
     * Compare every backing byte (including odd tail and row padding)
     * against a snapshot-based independent per-bit oracle. */
    {
        PAL_BITMAP16 wide;
        PAL_DDITarget wt;
        unsigned pass,dx,sx,dy,sy,code;
        static const unsigned codes[]={0xccu,0x66u,0x88u,0xeeu,0xb8u};
        header(&wide,4,1201,4,152,0x4004,4,0);
        wt.token=0x11110080UL; wt.bitmap=&wide;
        pattern=5;
        for(pass=0;pass<20u;++pass) {
            dx=(pass&1u)?3u:9u; sx=(pass&1u)?9u:3u;
            dy=(pass&2u)?1u:0u; sy=0;
            code=codes[pass/4u];
            for(y=0;y<4u;++y) for(x=0;x<1201u;++x) {
                want=(x*3u+x/7u+y*5u)&15u;
                raw_set(ram,&wide,x,y,want);
                raw_set(expected,&wide,x,y,want);
            }
            before=reads+writes;
            CHECK(pal_ddi_target_blit(h,&io,&wt,dx,dy,&wt,sx,sy,1189,3,
                                       (unsigned long)code<<16,&pattern,&colors));
            /* A COPY needs roughly one source read + one write per
             * plane byte, not one packed conversion per pixel. */
            if(code==0xccu) CHECK(reads+writes-before<3700UL);
            for(y=0;y<3u;++y) for(x=0;x<1189u;++x) {
                sv=((sx+x)*3u+(sx+x)/7u+(sy+y)*5u)&15u;
                dv=((dx+x)*3u+(dx+x)/7u+(dy+y)*5u)&15u;
                raw_set(expected,&wide,dx+x,dy+y,oracle(code,5u,sv,dv,15u));
            }
            CHECK(!memcmp(ram,expected,sizeof(ram)));
        }
        {
            RG_Brush brush;
            rg_pixel tile[64];
            PAL_DDIDrawMode mode;
            PAL_POINT16 pts[2];
            PAL_Rect16 clip;
            for(y=0;y<8u;++y) for(x=0;x<8u;++x)
                tile[y*8u+x]=tile_val(1,x,y);
            CHECK(rg_brush_realize_pattern_physical(RG_FMT_INDEX4,tile,3,5,&brush));
            pts[0].x=0; pts[0].y=2; pts[1].x=0; pts[1].y=1201;
            clip.left=3;clip.right=1198;clip.top=0;clip.bottom=4;
            mode.background_mode=2;mode.text=3;mode.background=12;
            for(pass=1;pass<=16u;++pass) {
                mode.rop2=(PAL_U16)pass;
                code=((pass-1u)&3u)*5u|((pass-1u)&12u)*20u;
                for(x=0;x<1201u;++x) {
                    dv=(x*7u+x/9u)&15u;
                    raw_set(ram,&wide,x,2,dv); raw_set(expected,&wide,x,2,dv);
                }
                before=reads+writes;
                CHECK(pal_ddi_target_output(h,&io,&wt,4,2,pts,&clip,0,&brush,&mode));
                CHECK(reads+writes-before<=1200UL);
                for(x=3;x<1198u;++x) {
                    dv=(x*7u+x/9u)&15u;
                    want=oracle(code,tile_val(1,(x+3u)&7u,7u),0,dv,15u);
                    raw_set(expected,&wide,x,2,want);
                }
                CHECK(!memcmp(ram,expected,sizeof(ram)));
            }
            puts("PASS: wide patterned brush scanline all ROP2, absolute phase, clipping and bounded traffic");
        }
        puts("PASS: multi-chunk shifted planar overlap, ROPs, raw padding and bounded copy traffic");
    }
    /* Validate all operands before any memory traffic. */
    conflict=huge; conflict.bmWidth=639;
    alias.bitmap=&conflict;
    invalid=small; invalid.bmBitsPixel=8;
    bad=t[1];bad.bitmap=&invalid;
    before=reads+writes;previous=0xdeadUL;
    CHECK(!pal_ddi_target_blit(h,&io,&ht,0,0,&alias,0,0,4,4,0xcc0000UL,0,0));
    CHECK(!pal_ddi_target_blit(h,&io,&t[1],0,0,&bad,0,0,4,4,0xcc0000UL,0,0));
    CHECK(!pal_ddi_target_blit(h,&io,&t[1],0,0,&t[2],0,0,4,4,0xcc0000UL,0,0));
    CHECK(!pal_ddi_target_blit(h,&io,&t[1],0,0,0,0,0,4,4,0xf00000UL,0,0));
    colors.background=16;
    CHECK(!pal_ddi_target_blit(h,&io,&t[1],0,0,&t[2],0,0,4,4,0xcc0000UL,0,&colors));
    colors.background=12; colors.text=16;
    CHECK(!pal_ddi_target_blit(h,&io,&t[1],0,0,&t[2],0,0,4,4,0xcc0000UL,0,&colors));
    colors.text=3;
    /* Same logical INDEX4 width/stride but different physical plane
     * pitch must not be mistaken for the identical backing view. */
    conflict=small; conflict.bmWidthBytes+=2;
    conflict.bmWidthPlanes=(PAL_U32)conflict.bmWidthBytes*conflict.bmHeight;
    alias.bitmap=&conflict;
    CHECK(!pal_ddi_target_blit(h,&io,&t[1],0,0,&alias,0,0,4,4,0xcc0000UL,0,0));
    conflict=small; conflict.bmBits+=2; alias.bitmap=&conflict;
    CHECK(!pal_ddi_target_blit(h,&io,&t[1],0,0,&alias,0,0,4,4,0xcc0000UL,0,0));
    conflict.bmBits+=1024; alias.token=t[1].token;
    CHECK(!pal_ddi_target_blit(h,&io,&t[1],0,0,&alias,0,0,4,4,0xcc0000UL,0,0));
    pattern=16;
    CHECK(!pal_ddi_target_blit(h,&io,&t[1],0,0,0,0,0,4,4,0xf00000UL,&pattern,0));
    bad=t[1];bad.token=token;
    CHECK(!pal_ddi_target_pixel(h,&io,&bad,0,0,0,0,&previous));
    bad=t[0];bad.token=token+1;
    CHECK(!pal_ddi_target_pixel(h,&io,&bad,0,0,0,0,&previous));
    CHECK(previous==0xdeadUL && before==reads+writes);
    /* Source-independent op ignores even malformed source; pattern
     * independent op ignores invalid pattern. */
    CHECK(pal_ddi_target_blit(h,&io,&t[1],0,0,&bad,0,0,1,1,0x550000UL,&pattern,0));
    CHECK(pal_ddi_target_pixel(h,&io,&t[1],0,0,0,0,&v) && v==3);
    raw_set(expected,&small,0,0,3);
    CHECK(!memcmp(ram,expected,sizeof(ram)) && !faults);
    CHECK(!policy_color_contract(&h->policy));
    CHECK(!output_exclusion_contract(&h->policy));
    CHECK(!object_tests(h,&io,t,&ht));
    puts("PASS: staged target routing, 13824 ROP3 pixels, raw DDB/mono selector crossings, clipping, alias and refusal guards");
    return 0;
}

/* Identical adapter, different hardware lookup and palette policy.
 * Flat reference screen here, native INDEX8 exports separately tested. */
typedef struct PackedHost {
    RG_Device device;
    PAL_U32 token;
    int active;
} PackedHost;
static RG_Device *packed_screen(void *ctx,PAL_U32 token)
{
    PackedHost *h=(PackedHost *)ctx;
    return h->active && token==h->token?&h->device:0;
}
static rg_u8 packed_pixels[20*8];
static void packed_raw(unsigned kind,unsigned x,unsigned y,unsigned value,
                       const PAL_BITMAP16 *color,const PAL_BITMAP16 *mono)
{
    if(kind==0) packed_pixels[y*20+x]=(rg_u8)value;
    else if(kind==1) {
        ram[bank(0x5004)][(color->bmBits&65535UL)+y*(unsigned)color->bmWidthBytes+x]=(rg_u8)value;
        expected[bank(0x5004)][(color->bmBits&65535UL)+y*(unsigned)color->bmWidthBytes+x]=(rg_u8)value;
    } else {
        raw_set(ram,mono,x,y,value);raw_set(expected,mono,x,y,value);
    }
}
int test_index8_targets(void)
{
    PackedHost host;
    PAL_DDISession h;
    PAL_DDIMemory io;
    PAL_BITMAP16 color,mono,huge,tile_hdr,bad;
    PAL_DDITarget t[3],ht,tt,alias;
    PAL_DDIDrawMode mode;
    PAL_LogicalPen lp;
    PAL_LogicalBrush lb;
    RG_Palette palette;
    RG_Color rgb;
    RG_Brush br,legacy,resolved,tiles[2];
    RG_Pen pen,old_pen;
    PAL_POINT16 pt[2];
    PAL_U32 v,pat;
    PAL_DDIMaskColors mc;
    unsigned short map[256];
    unsigned d,s,c,k,x,y,p,sv,dv,want,i,idx,bit;
    unsigned long before;
    memset(ram,0xa5,sizeof(ram));memset(expected,0xa5,sizeof(expected));
    memset(packed_pixels,0xa5,sizeof(packed_pixels));
    host.token=0x12340000UL;host.active=1;
    CHECK(rg_init(&host.device,packed_pixels,20,8,20,sizeof(packed_pixels),RG_FMT_INDEX8));
    rg_palette_init(&palette);
    for(i=0;i<256;++i) map[i]=(unsigned short)i;
    map[20]=111;
    CHECK(rg_palette_set_translation(&palette,map));
    h.screen=packed_screen;h.screen_context=&host;h.token=host.token;
    CHECK(pal_ddi_policy_index8(&h.policy,&palette));
    CHECK(!policy_color_contract(&h.policy));
    CHECK(!output_exclusion_contract(&h.policy));
    io.cookie=0;io.read=rd;io.write=wr;
    header(&color,1,19,7,20,0x5004,12,0);color.bmBitsPixel=8;
    header(&mono,1,19,7,4,0x6004,8,0);
    header(&huge,1,641,130,642,0x2004,0,102);huge.bmBitsPixel=8;
    t[0].token=h.token;t[0].bitmap=0;
    t[1].token=0x11220000UL;t[1].bitmap=&color;
    t[2].token=0x11220020UL;t[2].bitmap=&mono;
    ht.token=0x11220040UL;ht.bitmap=&huge;
    /* Compare shared INDEX8 object policy with the previous realization primitives
     * over literal RGB and translated logical palette indices. */
    memset(&lp,0,sizeof(lp));memset(&lb,0,sizeof(lb));
    for(i=0;i<512;++i) {
        lp.color=i<256?(PAL_U32)i*0x010101UL:0xff000000UL|(i-256u);
        lp.width.x=7;lp.style=RG_PEN_INSIDEFRAME;
        CHECK(pal_ddi_pen_realize(&h.policy,&lp,&pen));
        CHECK(rg_pen_realize(&palette,lp.style,lp.width.x,lp.color,&old_pen));
        CHECK(!memcmp(&pen,&old_pen,sizeof(pen)));
        lb.style=RG_BRUSH_SOLID;lb.color=lp.color;
        CHECK(pal_ddi_brush_realize(&h.policy,&lb,3,5,&br));
        CHECK(rg_brush_realize(&palette,lb.style,lb.color,0,0,3,5,&legacy));
        if(i<256) legacy.tile[0]=lb.color|PAL_SOLID_RGB_TAG;
        CHECK(!memcmp(&br,&legacy,sizeof(br)));
        CHECK(pal_ddi_brush_resolve(&h.policy,RG_FMT_INDEX1,&br,0,&resolved));
        CHECK(pal_object_mono_brush(&palette,&legacy));
        CHECK(!memcmp(&resolved,&legacy,sizeof(resolved)));
    }
    lb.style=RG_BRUSH_HATCHED;lb.color=0xff000014UL;lb.background=0xff000014UL;
    CHECK(pal_ddi_brush_realize(&h.policy,&lb,0,0,&br) && br.background==111 && br.foreground==111);
    /* Capture packed and mono brush tiles in the same generic resolver. */
    for(k=0;k<2;++k) {
        header(&tile_hdr,1,8,8,k?8:2,0x4004,64,0);
        tile_hdr.bmBitsPixel=(unsigned char)(k?8:1);
        tt.token=0x11110000UL;tt.bitmap=&tile_hdr;
        for(y=0;y<8;++y) for(x=0;x<8;++x) {
            p=(x*43u+y*71u)&(k?255u:1u);
            if(k) ram[bank(0x4004)][64+y*8+x]=(rg_u8)p;
            else raw_set(ram,&tile_hdr,x,y,p);
        }
        CHECK(pal_ddi_target_tile(&h,&io,&tt,3,5,&tiles[k]));
        for(y=0;y<8;++y) for(x=0;x<8;++x)
            CHECK(tiles[k].tile[y*8+x]==((x*43u+y*71u)&(k?255u:1u)));
    }
    /* Raw and both pattern depths: 3 x 9 x 256 x 6 comparisons,
     * high color indices deliberately exercise the full byte mask. */
    for(k=0;k<3;++k) for(d=0;d<3;++d) for(s=0;s<3;++s)
    for(c=0;c<256;++c) {
        mode.rop2=13;mode.background_mode=2;
        mode.text=d==2?0:203;mode.background=d==2?255:171;
        mc.text=mode.text;mc.background=mode.background;
        pat=d==2?1:0xa6;
        for(y=0;y<2;++y) for(x=0;x<3;++x) {
            sv=(37*x+67*y+s*93u)&(s==2?1u:255u);
            dv=(53*x+91*y+d*101u)&(d==2?1u:255u);
            packed_raw(s,x,y,sv,&color,&mono);
            packed_raw(d,x+7,y+3,dv,&color,&mono);
        }
        if(k==0) CHECK(pal_ddi_target_blit(&h,&io,&t[d],7,3,&t[s],0,0,3,2,
                         (unsigned long)c<<16,&pat,&mc));
        else CHECK(pal_ddi_target_object_blit(&h,&io,&t[d],7,3,&t[s],0,0,3,2,
                         (unsigned long)c<<16,&tiles[k-1],&mode));
        for(y=0;y<2;++y) for(x=0;x<3;++x) {
            sv=(37*x+67*y+s*93u)&(s==2?1u:255u);
            dv=(53*x+91*y+d*101u)&(d==2?1u:255u);
            if(s==2 && d!=2) sv=sv?171:203;
            if(s!=2 && d==2) sv=sv==255;
            if(k==0) p=(unsigned)pat;
            else {
                p=(((x+7+5)&7u)*43u+((y+3+3)&7u)*71u)&(k==1?1u:255u);
                if(k==1) p=d==2?p:(p?171u:203u);
                else if(d==2) {
                    CHECK(rg_palette_get_entry(&palette,p,&rgb));
                    bit=((unsigned)rgb.red+rgb.green+rgb.blue>=383u);
                    p=bit;
                }
            }
            want=oracle(c,p,sv,dv,d==2?1u:255u);
            CHECK(pal_ddi_target_pixel(&h,&io,&t[d],x+7,y+3,0,0,&v) && v==want);
            if(d==1) expected[bank(0x5004)][12+(y+3)*20+x+7]=(rg_u8)want;
            else if(d==2) raw_set(expected,&mono,x+7,y+3,want);
        }
        CHECK(!memcmp(ram[bank(0x5004)],expected[bank(0x5004)],65536) &&
              !memcmp(ram[bank(0x6004)],expected[bank(0x6004)],65536));
    }
    /* Packed huge crossing and overlap, no special INDEX8 blit code. */
    for(y=0;y<3;++y) for(x=0;x<19;++x)
        CHECK(pal_ddi_target_pixel(&h,&io,&t[1],x,y,(x*31+y*67)&255,13,&v));
    CHECK(pal_ddi_target_blit(&h,&io,&ht,622,101,&t[1],0,0,19,3,0xcc0000UL,0,0));
    for(y=0;y<3;++y) for(x=0;x<19;++x) {
        idx=(101+y)/102;want=(x*31+y*67)&255;
        CHECK(ram[idx][((101+y)%102)*642+622+x]==want);
    }
    alias=ht;alias.token+=2;
    CHECK(pal_ddi_target_blit(&h,&io,&ht,623,102,&alias,622,101,18,2,0xcc0000UL,0,0));
    for(y=0;y<2;++y) for(x=0;x<18;++x)
        CHECK(ram[1][y*642+623+x]==((x*31+y*67)&255));
    /* Geometry and policy mismatch guards. */
    lb.style=RG_BRUSH_SOLID;lb.color=0xff000014UL;
    CHECK(pal_ddi_brush_realize(&h.policy,&lb,0,0,&br));
    pt[0].x=1;pt[0].y=1;pt[1].x=4;pt[1].y=4;
    CHECK(pal_ddi_target_output(&h,&io,&t[0],6,2,pt,0,0,&br,&mode));
    for(y=1;y<4;++y) for(x=1;x<4;++x) CHECK(packed_pixels[y*20+x]==111);
    before=reads+writes;
    bad=color;bad.bmPlanes=4;bad.bmBitsPixel=1;
    alias=t[1];alias.bitmap=&bad;
    CHECK(!pal_ddi_target_pixel(&h,&io,&alias,0,0,0,0,&v));
    host.active=0;
    CHECK(!pal_ddi_target_pixel(&h,&io,&t[1],0,0,0,0,&v));
    CHECK(before==reads+writes && !faults);
    puts("PASS: same DDI adapter on INDEX8, 41472 raw/pattern ROP3 comparisons, 512 native-policy parity cases, huge packed and geometry");
    return 0;
}
