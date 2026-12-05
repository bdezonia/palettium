/* Host tests compile the ACTUAL Win16 text entry points with strictly
 * synthetic selector APIs. The compiler's FAR ABI is NOT emulated here;
 * actual Win16 validation still needs Open Watcom and the Windows VM. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "rgfx.h"
#include "pal_gdiinfo.h"
#include "pal_screen_ddi.h"
#include "pal_screen_host.h"
#include "pal_bitmap_device.h"
#include "rg_gdi_text.h"
#include "rg_gdi_blit.h"
#include "pal_font16.h"
#include "driver_syntax.h"

static unsigned char font_area[256];
static unsigned char bitmap_source[512], bitmap_dest[512];
static PAL_BITMAP16 source_header, dest_header, pattern_header;
static unsigned char pattern_bytes[64];
static unsigned char huge_segments[2][65536UL];
static unsigned char raw_segments[3][65536UL];
static unsigned raw_offset,raw_selector=0x70u,raw_read_checks,raw_write_checks;
static int raw_bad;
static DWORD raw_flags=1UL;
DWORD GetWinFlags(void) { return raw_flags; }
int IsBadHugeReadPtr(const void *p,DWORD bytes)
{
    if (p==&pattern_header) return bytes>sizeof(pattern_header);
    if (p==pattern_bytes) return bytes>sizeof(pattern_bytes);
    ++raw_read_checks;
    return raw_bad || p!=raw_segments[0]+raw_offset ||
        bytes>sizeof(raw_segments)-raw_offset;
}
int IsBadHugeWritePtr(void *p,DWORD bytes)
{
    ++raw_write_checks;
    return raw_bad || p!=raw_segments[0]+raw_offset ||
        bytes>sizeof(raw_segments)-raw_offset;
}

void *paldiag_test_mk_fp(unsigned selector,unsigned offset)
{
    if (selector==0x90u && offset==0u) return &pattern_header;
    if (selector==0x98u && offset<sizeof(pattern_bytes)) return pattern_bytes+offset;
    if (selector>=0x70u && selector<=0x80u && (selector-0x70u)%8u==0u) {
        assert(offset<65536UL);
        return raw_segments[(selector-0x70u)/8u]+offset;
    }
    if (selector==0x50u || selector==0x58u) {
        assert(offset<65536UL);
        return huge_segments[(selector-0x50u)/8u]+offset;
    }
    if (selector==0x30u || selector==0x40u) {
        assert(offset<sizeof(bitmap_source));
        return (selector==0x30u?bitmap_source:bitmap_dest)+offset;
    }
    assert(offset < sizeof(font_area));
    return font_area+offset;
}
PAL_U32 pal_ddi_far_token(PAL_U16 seg, PAL_U16 off)
{ return ((PAL_U32)seg<<16)|off; }
int pal_screen_host_output_ready(PAL_ScreenHost *host,PAL_U32 token)
{ return host && host->running && token && token==host->ddi.screen_token; }
int pal_screen_host_bitblt(PAL_ScreenHost *h,PAL_U32 dt,int dx,int dy,
    PAL_U32 st,int sx,int sy,int width,int height,unsigned long rop)
{
    if (!h || !h->running || dt!=h->ddi.screen_token || st!=dt) return 0;
    return rg_gdi_blit_rop3(&h->device,&h->device,dx,dy,sx,sy,width,height,rop);
}

/* Screen ColorInfo delegates to the same palette helper as the host. */
int pal_screen_host_colorinfo(PAL_ScreenHost *h,PAL_U32 token,
                               PAL_U32 input,int forward,
                               PAL_U32 *logical,PAL_U32 *physical)
{
    rg_pixel rgb,index=0;
    if (!h || !h->running || token!=h->ddi.screen_token || !logical ||
        !rg_palette_color_info(&h->palette,input,forward,&rgb,&index)) return 0;
    *logical=(PAL_U32)rgb;
    if (forward) *physical=(PAL_U32)index;
    return 1;
}

/* Simulate an offset only for a selected host pointer. This tests
 * actual guard branches, not protected-mode selector access. */
static const void *offset_pointer;
static unsigned simulated_offset;
static unsigned test_fp_off(const void *p)
{ return p == raw_segments[0]+raw_offset ? raw_offset :
        p == offset_pointer ? simulated_offset : 0u; }
#undef FP_OFF
#define FP_OFF(pointer) test_fp_off(pointer)
#undef FP_SEG
#define FP_SEG(pointer) ((const void *)(pointer)==raw_segments[0]+raw_offset?raw_selector: (const void *)(pointer)==&source_header?0x10u:(const void *)(pointer)==&dest_header?0x20u:0x08u)

#if defined(PAL_WIN31_BOOTTRACE)
static unsigned trace_pixels, trace_nonzero, trace_hash;
static unsigned history_trace_count, history_trace_shapes;
static unsigned source_pixels, source_nonzero, source_hash;
static int trace_source;
static unsigned mask_blt,mask_dib,mask_output,mask_before,mask_after,mask_src;
static unsigned mask_last_result, mask_last_op, mask_last_ones;
static unsigned mask_object_count, mask_object_values[10];
static PAL_U32 mask_last_hash;
static unsigned ctrl_src[12], ctrl_dst[12], ctrl_after[12], ctrl_mode[6];
static unsigned ctrl_result,ctrl_calls,ctrl_mode_calls,ctrl_op;
static unsigned save_get[9],save_source[8],save_buffer[5],save_result[2];
static unsigned save_src_lo[9],save_src_hi[9],save_out_lo[9],save_out_hi[9];
static unsigned save_palette[4],save_calls;
static unsigned draw_realize[8],draw_output[9],draw_text[9],draw_color[7],draw_blt[6],draw_logical[11];
static void parse_control(const char *p,unsigned *v,unsigned n)
{
    unsigned i;
    for (i=0;i<n;++i) {
        assert(*p==' ' && sscanf(p+1,"%4x",&v[i])==1);
        p+=5;
    }
    assert(!*p);
}
static unsigned op_rows,op_coverage,op_last[10];
static unsigned hang_blt_enter,hang_blt_return,hang_dib_enter,hang_dib_return;
void pal_boottrace(const char *event) {
    if (!strncmp(event,"OP COUNT ",9)) {
        parse_control(event+8,op_last,10u); ++op_rows;
    }
    if (!strncmp(event,"OP COVERAGE ",12)) ++op_coverage;
    if (!strncmp(event,"DRAW REALIZE ",13)) parse_control(event+12,draw_realize,8u);
    if (!strncmp(event,"DRAW OUTPUT ",12)) parse_control(event+11,draw_output,9u);
    if (!strncmp(event,"DRAW TEXT ",10)) parse_control(event+9,draw_text,9u);
    if (!strncmp(event,"DRAW LOGICAL ",13)) parse_control(event+12,draw_logical,11u);
    if (!strncmp(event,"DRAW COLOR ",11)) parse_control(event+10,draw_color,7u);
    if (!strncmp(event,"DRAW BLT ",9)) parse_control(event+8,draw_blt,6u);
    if (!strncmp(event,"SAVE GET ",9)) parse_control(event+8,save_get,9u);
    if (!strncmp(event,"SAVE SOURCE ",12)) parse_control(event+11,save_source,8u);
    if (!strncmp(event,"SAVE BUFFER ",12)) parse_control(event+11,save_buffer,5u);
    if (!strncmp(event,"SAVE SRC LO ",12)) parse_control(event+11,save_src_lo,9u);
    if (!strncmp(event,"SAVE SRC HI ",12)) parse_control(event+11,save_src_hi,9u);
    if (!strncmp(event,"SAVE OUT LO ",12)) parse_control(event+11,save_out_lo,9u);
    if (!strncmp(event,"SAVE OUT HI ",12)) parse_control(event+11,save_out_hi,9u);
    if (!strncmp(event,"SAVE PALETTE ",13)) parse_control(event+12,save_palette,4u);
    if (!strncmp(event,"SAVE RESULT ",12)) {
        parse_control(event+11,save_result,2u); ++save_calls;
    }
    if (!strncmp(event,"CTRL SRC ",9)) parse_control(event+8,ctrl_src,12u);
    if (!strncmp(event,"CTRL DST ",9)) parse_control(event+8,ctrl_dst,12u);
    if (!strncmp(event,"CTRL AFTER ",11)) parse_control(event+10,ctrl_after,12u);
    if (!strncmp(event,"CTRL MODE ",10)) {
        parse_control(event+9,ctrl_mode,6u); ++ctrl_mode_calls;
    }
    if (!strncmp(event,"CTRL RESULT ",12)) {
        assert(sscanf(event+12,"%x %x",&ctrl_op,&ctrl_result)==2); ++ctrl_calls;
    }
    if (!strncmp(event,"MASK BLT ",9)) ++mask_blt;
    if (!strncmp(event,"MASK DIB ",9)) ++mask_dib;
    if (!strncmp(event,"MASK OUTPUT ",12)) ++mask_output;
    if (!strncmp(event,"MASK SRC ",9)) ++mask_src;
    if (!strncmp(event,"MASK BEFORE ",12)) ++mask_before;
    if (!strncmp(event,"MASK AFTER ",11)) {
        unsigned v[12];
        ++mask_after;
        assert(sscanf(event+11,"%x %x %x %x %x %x %x %x %x %x %x %x",
             &v[0],&v[1],&v[2],&v[3],&v[4],&v[5],&v[6],&v[7],&v[8],
             &v[9],&v[10],&v[11])==12);
        mask_last_ones=v[9]; mask_last_hash=((PAL_U32)v[10]<<16)|v[11];
    }
    if (!strncmp(event,"MASK OBJECT ",12)) {
        ++mask_object_count;
        assert(sscanf(event+12,"%x %x %x %x %x %x %x %x %x %x",
            &mask_object_values[0],&mask_object_values[1],&mask_object_values[2],
            &mask_object_values[3],&mask_object_values[4],&mask_object_values[5],
            &mask_object_values[6],&mask_object_values[7],&mask_object_values[8],
            &mask_object_values[9])==10);
    }
    if (!strncmp(event,"MASK RESULT ",12))
        assert(sscanf(event+12,"%x %x",&mask_last_op,&mask_last_result)==2);
    if (!strcmp(event,"DDI BitBlt ENTER")) ++hang_blt_enter;
    if (!strcmp(event,"DIB ENTER")) ++hang_dib_enter;
    if (!strcmp(event,"BMP SOURCE")) trace_source=1;
    if (!strcmp(event,"BMP DEST AFTER")) trace_source=0;
}
void pal_boottrace_hex(const char *event,unsigned value)
{
    if (!strcmp(event,"CURSOR HISTORY COUNT")) history_trace_count=value;
    if (!strcmp(event,"CURSOR HISTORY SHAPE")) ++history_trace_shapes;
    if (!strcmp(event,"DDI BitBlt RETURN LO")) ++hang_blt_return;
    if (!strcmp(event,"DIB RETURN")) ++hang_dib_return;
    if (!strcmp(event,"BMP SAMPLE PIXELS")) {
        if (trace_source) source_pixels=value; else trace_pixels=value;
    } else if (!strcmp(event,"BMP NONZERO")) {
        if (trace_source) source_nonzero=value; else trace_nonzero=value;
    } else if (!strcmp(event,"BMP HASH")) {
        if (trace_source) source_hash=value; else trace_hash=value;
    }
}
#endif

/* Include the real Win16 implementation to exercise exported wrappers.
 * Unused Win16 DDI functions are dropped via --gc-sections at link time. */
#include "../windows/win31/palddi.c"

static unsigned cursor_pixel_writes;
static void count_cursor_pixel(RG_Device *d,int x,int y,rg_pixel v)
{
    if (x==3 && y==0) ++cursor_pixel_writes;
    rg_software_pixel(d,x,y,v);
}
static unsigned char pixels[32u*24u];
static unsigned char dib_header[1064], dib_data[256], dib_out[256];
static void dib_word(unsigned at,unsigned value)
{
    dib_header[at]=(unsigned char)value;
    dib_header[at+1]=(unsigned char)(value>>8);
}
static void dib_quad(unsigned i, unsigned long rgb)
{
    dib_header[40+4*i]=(unsigned char)(rgb>>16);
    dib_header[41+4*i]=(unsigned char)(rgb>>8);
    dib_header[42+4*i]=(unsigned char)rgb;
    dib_header[43+4*i]=0;
}
static void make_dib(unsigned width,unsigned height,unsigned bpp)
{
    memset(dib_header,0,sizeof(dib_header));
    dib_word(0,40); dib_word(4,width); dib_word(8,height);
    dib_word(12,1); dib_word(14,bpp);
}

static PAL_ScreenHost host;
static void ww(unsigned n,unsigned x)
{ font_area[n]=(unsigned char)x; font_area[n+1]=(unsigned char)(x>>8); }
static void make_font(void)
{
    static const unsigned char a[8]={0x18,0x24,0x42,0x7E,0x42,0x42,0x42,0};
    static const unsigned char b[8]={0x7C,0x42,0x42,0x7C,0x42,0x42,0x7C,0};
    unsigned i;
    memset(font_area,0,sizeof(font_area));
    ww(20,8); ww(22,8); ww(27,8);
    font_area[29]='A';font_area[30]='B';font_area[31]=0;
    ww(52,8);ww(54,64);ww(56,8);ww(58,72);ww(60,8);ww(62,80);
    for(i=0;i<8;++i) {font_area[64+i]=a[i];font_area[72+i]=b[i];}
}
int main(void)
{
    unsigned char cursor_shape[76];
    WORD mouse_info[2];
    RG_Brush solid;
    PAL_POINT16 pts[3];
    short mode[16];
    short clip[4],opaque[4],widths[2];
    DWORD ext;
    WORD glyph_widths[3]={1000u,1000u,1000u};
    WORD query_escape=8u;
    WORD palette_table[256];
    unsigned i;
    unsigned char str[2]={'A','B'};
    make_font();
    assert(pal_far_range(0u,65536UL));
    assert(!pal_far_range(0u,65537UL));
    assert(pal_far_range(65535u,1UL));
    assert(!pal_far_range(65535u,2UL));
    assert(!pal_far_range(1u,0xffffffffUL));
    /* Exercise v0045 DDK-required exports using the real Win16 source. */
    assert(Control(0,8u,&query_escape,0)==1u);
    query_escape=9u;
    assert(Control(0,8u,&query_escape,0)==0u);
    assert(Control(0,9u,&query_escape,0)==0u);
    assert(EnumDFonts(0,0,0,0)==1u);
    assert(EnumObj(0,1u,0,0)==1u);
    assert(DeviceBitmap(0,0u,0,0)==0u);
    assert(SetAttribute(0,0u,0u,0u)==0u);
    assert(FastBorder(0,0u,0u,0UL,0,0,0,0)==0UL);
    assert(GetCharWidth(0,glyph_widths,'A','C',font_area,0,0)==1u);
    assert(glyph_widths[0]==8u && glyph_widths[1]==8u && glyph_widths[2]==8u);
    glyph_widths[0]=1000u;
    assert(GetCharWidth(0,glyph_widths,'C','A',font_area,0,0)==0u);
    assert(glyph_widths[0]==1000u);
    assert(GetCharWidth(0,glyph_widths,'A','A',0,0,0)==0u);
    memset(&host,0,sizeof(host));
    assert(rg_init(&host.device,pixels,32,24,32,32UL*24UL,RG_FMT_INDEX8));
    host.running=1;
    host.ddi.screen_token=pal_ddi_far_token(0x08u,0u);
    pal_active_host=&host;
    rg_palette_init(&host.palette);
    for (i=0;i<256u;++i) palette_table[i]=0xffffu;
    offset_pointer=palette_table;
    simulated_offset=65025u;
    GetPalTrans(palette_table);
    for (i=0;i<256u;++i) assert(palette_table[i]==0xffffu);
    simulated_offset=65024u; /* exactly fits 512 bytes */
    GetPalTrans(palette_table);
    for (i=0;i<256u;++i) assert(palette_table[i]==i);
    offset_pointer=0;
    memset(mode,0,sizeof(mode));
    mode[1]=1; /* transparent */
    mode[2]=2; /* bg physical index */
    mode[4]=9; /* foreground */
    clip[0]=0;clip[1]=0;clip[2]=32;clip[3]=24;
    opaque[0]=0;opaque[1]=0;opaque[2]=16;opaque[3]=8;
    memset(pixels,2,sizeof(pixels));
    ext=ExtTextOut((LPVOID)&host.pdevice,0,0,clip,(LPSTR)str,2,
         (LPVOID)font_area,(LPVOID)mode,0,0,0,0);
    assert(ext==0x00080010UL);
    assert(pixels[0u*32u+3u]==9);
    assert(pixels[0u*32u+4u]==9);
    assert(pixels[0u*32u+0u]==2);
    ext=StrBlt((LPVOID)&host.pdevice,0,10,clip,(LPSTR)str,2,
         (LPVOID)font_area,(LPVOID)mode,0);
    assert(ext==0x00080010UL);
    assert(pixels[10u*32u+3u]==9);
    for(i=0;i<32u*24u;++i) pixels[i]=5;
    ext=ExtTextOut((LPVOID)&host.pdevice,0,0,clip,(LPSTR)str,-2,
         (LPVOID)font_area,(LPVOID)mode,0,0,0,0);
    assert(ext==0x00080010UL);
    for(i=0;i<32u*24u;++i) assert(pixels[i]==5); /* measure only */
    widths[0]=4;widths[1]=6;
    ext=ExtTextOut((LPVOID)&host.pdevice,0,0,clip,(LPSTR)str,-2,
         (LPVOID)font_area,(LPVOID)mode,0,widths,0,0);
    assert(ext==0x0008000CUL); /* overlapping glyphs reach x=12 */
    /* Empty text without ETO_OPAQUE is a normal no-output sentinel,
     * not a renderer failure. The optional clip remains validated. */
    {
#if defined(PAL_WIN31_BOOTTRACE)
        unsigned budget=pal_text_fail_budget;
#endif
        assert(ExtTextOut(&host.pdevice,0,0,clip,0,0,0,mode,0,0,0,0)
               ==0x80000000UL);
        assert(ExtTextOut(&host.pdevice,0,0,clip,0,0,0,mode,0,0,opaque,4)
               ==0x80000000UL);
        assert(StrBlt(&host.pdevice,0,0,clip,0,0,0,mode,0)
               ==0x80000000UL);
        for(i=0;i<32u*24u;++i) assert(pixels[i]==5);
#if defined(PAL_WIN31_BOOTTRACE)
        assert(pal_text_fail_budget==budget);
#endif
        puts("PASS: zero-count non-opaque text preserves pixels, sentinel and failure budget");
    }
    ext=ExtTextOut((LPVOID)&host.pdevice,0,0,clip,(LPSTR)str,0,
         0,(LPVOID)mode,0,0,opaque,2);
    assert(ext==1UL && pixels[0]==2 && pixels[8u*32u]==5);
    ext=ExtTextOut((LPVOID)&host.pdevice,0,0,clip,(LPSTR)str,2,
         (LPVOID)font_area,(LPVOID)mode,0,0,opaque,6);
    assert(ext==0x00080010UL);
    assert(pixels[3]==9 && pixels[0]==2);
    /* Disjoint valid rectangles are a successful empty intersection. */
    {
        unsigned axis,opt,bkm;
        for (axis=0;axis<3u;++axis) for (opt=4u;opt<=6u;opt+=2u)
            for (bkm=1u;bkm<=2u;++bkm) {
                clip[0]=0; clip[1]=0; clip[2]=8; clip[3]=8;
                opaque[0]=(axis==1u)?0:12;
                opaque[1]=(axis==0u)?0:12;
                opaque[2]=opaque[0]+8; opaque[3]=opaque[1]+8;
                mode[1]=(short)bkm;
                memset(pixels,5,sizeof(pixels));
                ext=ExtTextOut(&host.pdevice,0,0,clip,(LPSTR)str,2,
                    font_area,mode,0,0,opaque,(WORD)opt);
                assert(ext==0x00080010UL);
                for(i=0;i<sizeof(pixels);++i) assert(pixels[i]==5);
                ext=ExtTextOut(&host.pdevice,0,0,clip,(LPSTR)str,-2,
                    font_area,mode,0,0,opaque,(WORD)opt);
                assert(ext==0x00080010UL);
                for(i=0;i<sizeof(pixels);++i) assert(pixels[i]==5);
            }
        ext=ExtTextOut(&host.pdevice,0,0,clip,0,0,0,mode,0,0,opaque,6);
        assert(ext==1UL);
        for(i=0;i<sizeof(pixels);++i) assert(pixels[i]==5);
        clip[0]=8; clip[1]=0; clip[2]=16; clip[3]=8;
        opaque[0]=0; opaque[1]=0; opaque[2]=8; opaque[3]=8;
        ext=ExtTextOut(&host.pdevice,0,0,clip,(LPSTR)str,2,
                    font_area,mode,0,0,opaque,6);
        assert(ext==0x00080010UL);
        for(i=0;i<sizeof(pixels);++i) assert(pixels[i]==5);
        /* A malformed INPUT rectangle is still rejected. */
        opaque[0]=9;
        ext=ExtTextOut(&host.pdevice,0,0,clip,(LPSTR)str,2,
                    font_area,mode,0,0,opaque,6);
        assert(ext==0x80000000UL);
        for(i=0;i<sizeof(pixels);++i) assert(pixels[i]==5);
        clip[0]=0; clip[1]=0; clip[2]=32; clip[3]=24;
        opaque[0]=0; opaque[1]=0; opaque[2]=16; opaque[3]=8;
        mode[1]=1;
    }
    /* Exercise the ACTUAL cursor exports against the ACTUAL text wrapper:
     * mouse movement cannot write video memory until CheckCursor runs,
     * and drawing behind cursor must update saved-under correctly. */
    memset(cursor_shape,0,sizeof(cursor_shape));
    cursor_shape[4]=8;cursor_shape[6]=8;cursor_shape[8]=4;
    for (i=0;i<32u;++i) cursor_shape[12u+i]=0xffu;
    cursor_shape[12]=0x7fu; /* top-left cursor pixel AND=0 */
    assert(Inquire(mouse_info)==4u);
    assert(mouse_info[0]==1u && mouse_info[1]==2u);
    memset(pixels,5,sizeof(pixels));
    pal_cursor16_bind(&pal_win16_cursor,&host.device);
    cursor_shape[10]=1;cursor_shape[11]=1;
    SetCursor(cursor_shape);
    assert(pixels[0]==0u); /* shape is displayed immediately at current position */
#if defined(PAL_WIN31_BOOTTRACE)
    assert(pal_cursor_mask_mismatches==0u);
    assert(pal_cursor_raw_counts[0]==1u && pal_cursor_raw_counts[1]==0u);
    assert(pal_cursor_raw_counts[2]==63u && pal_cursor_raw_counts[3]==0u);
    for (i=0;i<4u;++i)
        assert(pal_cursor_raw_counts[i]==pal_cursor_decoded_counts[i]);
#endif
    offset_pointer=cursor_shape;
    simulated_offset=65461u; /* only 75 bytes remain: reject without changing shape */
    SetCursor(cursor_shape);
    assert(pixels[0]==0u && pal_win16_cursor.wants_shape);
    simulated_offset=65460u; /* 76 bytes: exact fit */
    SetCursor(cursor_shape);
    assert(pixels[0]==0u);
    offset_pointer=0;
#if defined(PAL_WIN31_BOOTTRACE)
    assert(pal_cursor_history_used==1u && pal_cursor_history[0].calls==2u);
    assert(pal_cursor_history[0].visible==2u);
    /* A monochrome inverse tool cursor is distinct from the arrow;
     * exercise actual exported SetCursor, not a diagnostic-only fixture. */
    cursor_shape[12]=0xffu;
    cursor_shape[44]=0x80u;
    SetCursor(cursor_shape);
    assert(pixels[0]==250u);
    assert(pal_cursor_history_used==2u && pal_cursor_history[1].counts[3]==1u);
    assert(pal_cursor_history[1].visible==1u);
    cursor_shape[44]=0x40u; /* same counts, different mask */
    SetCursor(cursor_shape);
    assert(pal_cursor_history_used==3u && pixels[1]==250u);
    cursor_shape[44]=0;
    cursor_shape[12]=0x7fu;
    SetCursor(cursor_shape);
    assert(pal_cursor_history_used==3u && pal_cursor_history[0].calls==3u);
    assert(pixels[0]==0u && pixels[1]==5u);
    pal_cursor_trace_snapshot(1);
    assert(history_trace_count==3u && history_trace_shapes==3u);
    /* Saturate history with distinct hotspots; old records still update. */
    for (i=1;i<=PAL_CURSOR_HISTORY_MAX;++i) {
        cursor_shape[0]=(unsigned char)i;
        SetCursor(cursor_shape);
    }
    assert(pal_cursor_history_used==PAL_CURSOR_HISTORY_MAX);
    assert(pal_cursor_history_overflow==3u);
    cursor_shape[0]=0;
    SetCursor(cursor_shape);
    assert(pal_cursor_history[0].calls==4u && pixels[0]==0u);
#endif
    /* Diagnostic mode: timer entry leaves the mailbox pending, but
     * the normal task drawing boundary still applies the queued move. */
    pal_cursor_timer=0;
    MoveCursor(3u,0u);
    assert(pixels[3]==5u && pixels[0]==0u);
    CheckCursor();
    assert(pixels[3]==5u && pixels[0]==0u && pal_win16_cursor.incoming.ready);
    assert(Pixel(&host.pdevice,3,0,0,0)==5u);
    assert(pixels[3]==0u && pixels[0]==5u && !pal_win16_cursor.incoming.ready);
    pal_cursor_timer=1;
    MoveCursor(0u,0u); CheckCursor();
    assert(pixels[0]==0u && pixels[3]==5u);
    MoveCursor(3u,0u); CheckCursor();
    assert(pixels[3]==0u && pixels[0]==5u);
    /* Observe actual pixel dispatch at cursor's opaque pixel, not just
     * final visual equivalence (which would miss a hide/show cycle). */
    host.device.ops.pixel=count_cursor_pixel;
    cursor_pixel_writes=0;
    ext=ExtTextOut(&host.pdevice,0,10,clip,(LPSTR)str,2,
         font_area,mode,0,0,0,0);
    assert(ext==0x00080010UL && cursor_pixel_writes==0u);
    assert(rg_brush_realize(&host.palette,RG_BRUSH_SOLID,0x00FFFFFFUL,
                            0,0,0,0,&solid));
    mode[0]=13;
    pts[0].x=14;pts[0].y=12;pts[1].x=20;pts[1].y=15;
    assert(Output(&host.pdevice,6,2,pts,0,&solid,mode,clip)==1u);
    assert(cursor_pixel_writes==0u && pixels[12u*32u+14u]==255u);
    assert(Pixel(&host.pdevice,8,0,0,0)==5u);
    assert(Pixel(&host.pdevice,8,0,6,mode)==1u);
    assert(cursor_pixel_writes==0u && pixels[3]==0u);
    assert(Pixel(&host.pdevice,8,0,5,mode)==1u);
    /* Scan the unobscured row, and do not hide the cursor for a search
     * confined to a different row or to its right. */
    assert(ScanLR(&host.pdevice,8,0,5,1)==8u);
    assert(ScanLR(&host.pdevice,8,1,5,1)==8u);
    assert(cursor_pixel_writes==0u);
    assert(ScanLR(&host.pdevice,3,0,5,1)==3u);
    assert(ScanLR(&host.pdevice,3,0,0,1)==0xffffu);
    assert(ScanLR(&host.pdevice,3,0,5,3)==3u);
    assert(ScanLR(&host.pdevice,3,0,5,0)==0xffffu);
    assert(ScanLR(&host.pdevice,3,0,5,2)==0xffffu);
    assert(ScanLR(&host.pdevice,3,0,5,4)==0x8000u);
    assert(!cursor_pixel_writes);
    assert(pixels[3]==0u && pal_win16_cursor.image.visible);
    assert(!pal_win16_cursor.draw_depth);
    cursor_pixel_writes=0;
    /* Native DDB operations must not enter the screen cursor guard. */
    memset(&dest_header,0,sizeof(dest_header));
    dest_header.bmWidth=8; dest_header.bmHeight=2;
    dest_header.bmWidthBytes=8; dest_header.bmWidthPlanes=16;
    dest_header.bmPlanes=1; dest_header.bmBitsPixel=8;
    dest_header.bmBits=0x0040000cUL;
    memset(bitmap_dest,0,sizeof(bitmap_dest));
    assert(Pixel(&dest_header,3,0,255,mode)==1UL);
    assert(Pixel(&dest_header,3,0,0,0)==255UL);
    assert(ScanLR(&dest_header,0,0,255,1)==3u);
    assert(ScanLR(&dest_header,7,0,255,3)==3u);
    assert(ScanLR(&dest_header,0,0,255,0)==0u);
    assert(ScanLR(&dest_header,3,0,255,2)==2u);
    assert(ScanLR(&dest_header,4,0,255,1)==0xffffu);
    assert(!cursor_pixel_writes && pal_win16_cursor.image.visible);
    assert(!pal_win16_cursor.draw_depth && bitmap_dest[15]==255u);
    mode[0]=7; /* XOR */
    assert(Pixel(&dest_header,3,0,0x55,mode)==1UL);
    assert(bitmap_dest[15]==0xaau);
    mode[0]=13;
    assert(Pixel(&dest_header,3,0,256,mode)==0x80000000UL);
    assert(Pixel(&dest_header,-1,0,0,mode)==0x80000000UL);
    assert(Pixel(&dest_header,0,2,0,0)==0x80000000UL);
    assert(ScanLR(&dest_header,8,0,0,1)==0x8000u);
    assert(ScanLR(&dest_header,0,0,0,4)==0x8000u);
    assert(ScanLR(&dest_header,0,0,256,1)==0x8000u);
    offset_pointer=mode; simulated_offset=65535u;
    assert(Pixel(&dest_header,3,0,0,mode)==0x80000000UL);
    offset_pointer=0;
    mode[0]=0;
    assert(Pixel(&dest_header,3,0,0,mode)==0x80000000UL);
    mode[0]=13;
    assert(bitmap_dest[15]==0xaau && !cursor_pixel_writes);
    dest_header.bmType=1;
    assert(Pixel(&dest_header,0,0,0,0)==0x80000000UL);
    assert(ScanLR(&dest_header,0,0,0,1)==0x8000u);
    assert(Pixel(0,0,0,0,0)==0x80000000UL);
    assert(ScanLR(0,0,0,0,1)==0x8000u);
    dest_header.bmType=0;
    dest_header.bmBitsPixel=1; dest_header.bmWidth=9;
    dest_header.bmWidthBytes=2; dest_header.bmWidthPlanes=4;
    memset(bitmap_dest,0x5a,sizeof(bitmap_dest));
    assert(Pixel(&dest_header,8,1,1,mode)==1UL);
    assert(bitmap_dest[15]==0xdau && bitmap_dest[14]==0x5au);
    assert(Pixel(&dest_header,8,1,0xffffffffUL,0)==1UL);
    assert(ScanLR(&dest_header,8,1,1,3)==8u);
    assert(Pixel(&dest_header,8,1,2,mode)==0x80000000UL);
    assert(Pixel(&dest_header,8,1,0,mode)==1UL);
    assert(bitmap_dest[15]==0x5au);
    assert(!cursor_pixel_writes && !pal_win16_cursor.draw_depth);
#if defined(PAL_WIN31_BOOTTRACE)
    /* Optional tracing is independently bounded and quiet by default. */
    assert(pal_point_samples[0][2]==0u && pal_point_calls[0][2]>0u);
    pal_pixel_trace=1;
    for (i=0;i<40u;++i) {
        assert(Pixel(&dest_header,8,1,0,0)==0UL);
        assert(ScanLR(&dest_header,8,1,0,1)==8u);
    }
    assert(pal_point_samples[0][2]==32u && pal_point_samples[2][2]==32u);
    for (i=0;i<12u;++i)
        assert(Pixel(&dest_header,8,1,2,mode)==0x80000000UL);
    assert(pal_point_error_samples[1][2]==8u);
    assert(pal_point_failures[1][2]>=12u);
    pal_pixel_trace=0;
#endif
    puts("PASS: actual Pixel/ScanLR exports, small 1/8bpp DDBs, sentinels and read-through cursor scans");
#if defined(PAL_WIN31_BOOTTRACE)
    assert(pal_perf_rect>0u && pal_perf_pixel>=3u);
#endif
    pts[0].x=0;pts[0].y=0;pts[1].x=2;pts[1].y=4;
    pts[2].x=15;pts[2].y=18;
    assert(Output(&host.pdevice,4,3,pts,0,&solid,mode,clip)==1u);
    assert(cursor_pixel_writes==3u && pixels[3]==0u);
    assert(Pixel(&host.pdevice,3,0,0,0)==255u);
    /* Actual Output entry: bracketed screen scanlines defer redisplay
     * until ENDNSCAN, without carrying a drawing guard across calls. */
    assert(Output(&host.pdevice,80,0,0,0,0,0,0)==1u);
    assert(pal_win16_cursor.scan_active);
    assert(Output(&host.pdevice,4,3,pts,0,&solid,mode,clip)==1u);
    assert(!pal_win16_cursor.image.visible && !pal_win16_cursor.draw_depth);
    CheckCursor();
    assert(!pal_win16_cursor.image.visible);
    assert(Output(&host.pdevice,4,3,pts,0,&solid,mode,clip)==1u);
    assert(!pal_win16_cursor.image.visible);
    assert(Output(&host.pdevice,81,0,0,0,0,0,0)==1u);
    assert(pal_win16_cursor.image.visible && !pal_win16_cursor.scan_active);
    assert(pal_win16_cursor.scan_deferrals==2u);
    assert(Pixel(&host.pdevice,3,0,0,0)==255u);
    /* A malformed scan aborts a series and restores the cursor. */
    assert(Output(&host.pdevice,80,0,0,0,0,0,0)==1u);
    assert(Output(&host.pdevice,4,3,pts,0,&solid,mode,clip)==1u);
    assert(!pal_win16_cursor.image.visible);
    assert(Output(&host.pdevice,4,0,0,0,&solid,mode,clip)==(WORD)-1);
    assert(pal_win16_cursor.image.visible && !pal_win16_cursor.scan_active);
    /* Disable only scan batching. Hints still succeed; the timer
     * continues consuming movement and overlap exclusion remains intact. */
    pal_cursor_scan_batch=0;
    assert(Output(&host.pdevice,80,0,0,0,0,0,0)==1u);
    assert(!pal_win16_cursor.scan_active);
    assert(Output(&host.pdevice,4,3,pts,0,&solid,mode,clip)==1u);
    assert(pal_win16_cursor.image.visible && !pal_win16_cursor.draw_depth);
    MoveCursor(0u,0u); CheckCursor();
    assert(pal_win16_cursor.image.visible && pal_win16_cursor.image.x==0);
    MoveCursor(3u,0u); CheckCursor();
    assert(pal_win16_cursor.image.visible && pal_win16_cursor.image.x==3);
    assert(Output(&host.pdevice,81,0,0,0,0,0,0)==1u);
    assert(!pal_win16_cursor.scan_active);
    assert(Pixel(&host.pdevice,3,0,0,0)==255u);
    pal_cursor_scan_batch=1;
    /* Restore the preexisting test's initial saved-under value. */
    assert(Pixel(&host.pdevice,3,0,5,mode)==1u);
    host.device.ops.pixel=rg_software_pixel;
    mode[0]=0;
    assert(Pixel((LPVOID)&host.pdevice,3,0,0UL,0)==5UL);
    assert(pixels[3]==0u); /* read sees unobscured screen */
    ext=ExtTextOut((LPVOID)&host.pdevice,0,0,clip,(LPSTR)str,2,
         (LPVOID)font_area,(LPVOID)mode,0,0,0,0);
    assert(ext==0x00080010UL && pixels[3]==0u);
    assert(Pixel((LPVOID)&host.pdevice,3,0,7UL,(LPVOID)(mode))==
           0x80000000UL); /* unsupported ROP2 must not write */
    mode[0]=13; /* R2_COPYPEN */
    assert(Pixel((LPVOID)&host.pdevice,3,0,7UL,(LPVOID)(mode))==1UL);
    assert(pixels[3]==0u);
    SetCursor(0);
    assert(pixels[3]==7u); /* new underlying Pixel wins after restore */
    pal_cursor16_unbind(&pal_win16_cursor);
    /* Exercise native bitmap marshaling with two distinct selectors,
     * nonzero bit offsets, real bitmap validators and actual BitBlt.
     * This does NOT emulate Watcom FAR pointers or protected-mode ABI. */
    memset(&source_header,0,sizeof(source_header));
    source_header.bmWidth=32; source_header.bmHeight=64;
    source_header.bmWidthBytes=4; source_header.bmPlanes=1;
    source_header.bmBitsPixel=1; source_header.bmWidthPlanes=256;
    source_header.bmBits=0x00300010UL;
    dest_header=source_header;
    dest_header.bmBits=0x0040000cUL;
    memset(bitmap_source,0,sizeof(bitmap_source));
    memset(bitmap_dest,0xA5,sizeof(bitmap_dest));
    memset(bitmap_source+16,0xff,128);
    bitmap_source[16]=0x7f; /* black pixel at (0,0), rest transparent */
    bitmap_source[16+128]=0x40; /* invert the second pixel */
    assert(BitBlt(&dest_header,0,0,&source_header,0,0,32,64,
                  0x00CC0020UL,0,0));
    assert(!memcmp(bitmap_source+16,bitmap_dest+12,256));
    assert(bitmap_dest[11]==0xA5 && bitmap_dest[268]==0xA5);
#if defined(PAL_WIN31_BOOTTRACE)
    assert(source_pixels==2048u && trace_pixels==2048u);
    assert(source_nonzero==1024u && trace_nonzero==source_nonzero);
    assert(source_hash==trace_hash);
#endif
#if defined(PAL_WIN31_BOOTTRACE)
    /* Quiet mode avoids the diagnostic sampling path without changing the
     * actual bitmap copy. Preserve the remaining verbose budgets. */
    {
        unsigned budget=pal_bitmap_trace_budget, ddi=pal_ddi_trace_budget;
        unsigned dib=pal_dib_trace_budget;
        source_pixels=trace_pixels=0;
        pal_render_trace=0;
        memset(bitmap_dest+12,0,256);
        assert(BitBlt(&dest_header,0,0,&source_header,0,0,32,64,
                      0x00CC0020UL,0,0));
        assert(!memcmp(bitmap_source+16,bitmap_dest+12,256));
        assert(source_pixels==0u && trace_pixels==0u);
        assert(pal_bitmap_trace_budget==budget && pal_ddi_trace_budget==ddi);
        make_dib(32,64,1);
        dib_word(40,0); dib_word(42,255);
        for(i=0;i<64u;++i)
            memcpy(dib_data+4u*i,bitmap_source+16u+4u*(63u-i),4u);
        assert(DeviceBitmapBits(&source_header,0,0,64,dib_data,dib_header,0,0)==64u);
        assert(pal_dib_trace_budget==dib);
        assert(!memcmp(bitmap_source+16,bitmap_dest+12,256));
        /* Late hang tracing must survive exhausted budgets without
         * restoring pixel sampling or changing the drawing result. */
        pal_ddi_trace_budget=pal_dib_trace_budget=0;
        hang_blt_enter=hang_blt_return=hang_dib_enter=hang_dib_return=0;
        pal_hang_trace=1;
        assert(BitBlt(&dest_header,0,0,&source_header,0,0,32,64,
                      0x00CC0020UL,0,0));
        assert(DeviceBitmapBits(&source_header,0,0,64,dib_data,dib_header,0,0)==64u);
        assert(hang_blt_enter==1u && hang_blt_return==1u);
        assert(hang_dib_enter==1u && hang_dib_return==1u);
        assert(source_pixels==0u && trace_pixels==0u);
        assert(!pal_ddi_trace_budget && !pal_dib_trace_budget);
        assert(pal_bitmap_trace_budget==budget);
        assert(!memcmp(bitmap_source+16,bitmap_dest+12,256));
        pal_hang_trace=0;
        pal_ddi_trace_budget=ddi; pal_dib_trace_budget=dib;
        pal_render_trace=1;
        puts("PASS: late hang trace survives exhausted DDI and DIB budgets");
        puts("PASS: quiet rendering skips DDI, bitmap sampling and DIB traces");
    }
#endif
    /* Upload a bottom-up DIB to the actual bitmap before constructing the
     * cursor. Distinct top and bottom rows expose reversal bugs. */
    make_dib(32,64,1);
    dib_word(40,0); dib_word(42,255);
    for(i=0;i<64u;++i)
        memcpy(dib_data+4u*i,bitmap_source+16u+4u*(63u-i),4u);
    memset(bitmap_source+16,0,256);
    assert(CreateDIBitmap()==0u);
    assert(DeviceBitmapBits(&source_header,0,0,64,dib_data,dib_header,0,0)==64u);
    assert(!memcmp(bitmap_source+16,bitmap_dest+12,256));
    /* Real Win3.1 GDI.EXE monochrome DDB translation uses WORD 0000/FFFF,
     * not 0/255 palette indices. Reproduce v0071 rejected upload exactly. */
    dib_word(42,0xffffu);
    memset(bitmap_source+16,0,256);
    assert(DeviceBitmapBits(&source_header,0,0,64,dib_data,dib_header,0,0)==64u);
    assert(!memcmp(bitmap_source+16,bitmap_dest+12,256));
    /* Reversed black/white mapping must invert every pixel. */
    dib_word(40,0xffffu); dib_word(42,0);
    assert(DeviceBitmapBits(&source_header,0,0,64,dib_data,dib_header,0,0)==64u);
    for(i=0;i<256u;++i)
        assert((unsigned)bitmap_source[16u+i]+bitmap_dest[12u+i]==255u);
    dib_word(40,0); dib_word(42,0xffffu);
    assert(DeviceBitmapBits(&source_header,0,0,64,dib_data,dib_header,0,0)==64u);
    assert(!memcmp(bitmap_source+16,bitmap_dest+12,256));
    /* Partial scan upload begins at the supplied data, not at start*stride. */
    dib_data[0]=0xa5u;
    assert(DeviceBitmapBits(&source_header,0,3,1,dib_data,dib_header,0,0)==1u);
    assert(bitmap_source[16+4*60]==0xa5u);
    assert(bitmap_source[16+4*59]==bitmap_dest[12+4*59]);
    assert(DeviceBitmapBits(&source_header,0,0,1,0,dib_header,0,0)==0xffffu);
    offset_pointer=dib_data; simulated_offset=65533u;
    assert(DeviceBitmapBits(&source_header,0,0,1,dib_data,dib_header,0,0)==0xffffu);
    offset_pointer=0;
    dib_data[0]=bitmap_dest[12+4*60];
    assert(DeviceBitmapBits(&source_header,0,3,1,dib_data,dib_header,0,0)==1u);
    /* Restore entire image after partial test, then verify exact GET. */
    for(i=0;i<64u;++i)
        memcpy(dib_data+4u*i,bitmap_dest+12u+4u*(63u-i),4u);
    assert(DeviceBitmapBits(&source_header,0,0,64,dib_data,dib_header,0,0)==64u);
    assert(DeviceBitmapBits(&source_header,1,0,0,0,dib_header,0,0)==1u);
    assert(pal_dib_dword(dib_header+20)==256UL);
    { unsigned char trans[2]={0,255};
      assert(DeviceBitmapBits(&source_header,1,0,64,dib_out,dib_header,0,trans)==64u);
      assert(!memcmp(dib_out,dib_data,256));
    }
    /* Reject unsupported compression, invalid palette entries, scan range. */
    dib_word(16,1);
    assert(DeviceBitmapBits(&source_header,0,0,64,dib_data,dib_header,0,0)==0xffffu);
    dib_word(16,0); dib_word(42,256);
    assert(DeviceBitmapBits(&source_header,0,0,64,dib_data,dib_header,0,0)==0u);
    dib_word(42,255);
    assert(DeviceBitmapBits(&source_header,0,63,2,dib_data,dib_header,0,0)==0u);
    assert(!memcmp(bitmap_source+16,bitmap_dest+12,256));
#if defined(PAL_WIN31_BOOTTRACE)
    /* Selective tracing remains useful with ordinary RenderTrace off.
     * Exact raw-byte hash links the final DDB to the accepted cursor. */
    pal_render_trace=0; pal_mask_trace=1;
    pal_mask_serial=pal_mask_dropped=0;
    assert(BitBlt(&dest_header,0,0,&source_header,0,0,32,64,
                  0x00CC0020UL,0,0));
    assert(mask_blt==1u && mask_before==1u && mask_after==1u && mask_src==1u);
    assert(mask_last_op==1u && mask_last_result==1u && mask_last_ones==1024u);
    assert(!memcmp(bitmap_dest+12,bitmap_source+16,256));
    {
        PAL_U32 expected_hash=mask_last_hash;
        /* Ignored source is not sampled; invert twice restores DDB. */
        assert(BitBlt(&dest_header,0,0,&source_header,0,0,32,64,
                      0x00550009UL,0,0));
        assert(mask_src==1u && mask_last_hash!=expected_hash);
        assert(BitBlt(&dest_header,0,0,0,0,0,32,64,0x00550009UL,0,0));
        assert(mask_last_hash==expected_hash);
        assert(DeviceBitmapBits(&source_header,0,0,64,dib_data,dib_header,0,0)==64u);
        assert(mask_dib==1u && mask_last_op==4u && mask_last_result==64u);
        assert(mask_last_hash==expected_hash);
        assert(Output(&dest_header,99,0,0,0,0,0,0)==(WORD)-1);
        assert(mask_output==1u && mask_last_result==0xffffu && mask_last_op==5u);
        assert(mask_last_hash==expected_hash);
        assert(mask_before==5u && mask_after==5u);
    }
    pal_cursor_history_used=pal_cursor_history_overflow=0;
#endif
    /* Cursor mask is generated by actual bitmap transfer, not a second
     * handcrafted independent fixture. */
    memset(bitmap_dest,0,12);
    bitmap_dest[4]=32; bitmap_dest[6]=32; bitmap_dest[8]=4;
    bitmap_dest[10]=1; bitmap_dest[11]=1;
    memset(pixels,0x55,sizeof(pixels));
    pal_cursor16_bind(&pal_win16_cursor,&host.device);
    MoveCursor(0,0); CheckCursor();
    SetCursor(bitmap_dest);
    assert(pixels[0]==0 && pixels[1]==0xaa && pixels[2]==0x55);
#if defined(PAL_WIN31_BOOTTRACE)
    assert(pal_cursor_history_used==1u);
    assert(pal_cursor_history[0].hash==mask_last_hash);
    assert(pal_cursor_history[0].first_op==5u && pal_cursor_history[0].last_op==5u);
    pal_mask_serial=PAL_MASK_TRACE_MAX;
    assert(BitBlt(&dest_header,0,0,&source_header,0,0,32,64,
                  0x00CC0020UL,0,0));
    assert(pal_mask_dropped==1u && mask_last_op==5u);
    pal_mask_trace=0; pal_mask_serial=0;
    assert(BitBlt(&dest_header,0,0,&source_header,0,0,32,64,
                  0x00CC0020UL,0,0));
    assert(pal_mask_serial==0u && mask_last_op==5u);
    pal_render_trace=1;
    puts("PASS: small bitmap trace, exact cursor hash, ignored source, budget and quiet switch");
#endif
    SetCursor(0);
    assert(pixels[0]==0x55 && pixels[1]==0x55);
    pal_cursor16_unbind(&pal_win16_cursor);
    assert(BitBlt(&dest_header,0,0,0,0,0,32,64,0x00550009UL,0,0));
    for(i=0;i<256;++i)
        assert((unsigned)bitmap_dest[12+i]+bitmap_source[16+i]==255u);
    assert(BitBlt(&dest_header,0,0,0,0,0,32,64,0x00550009UL,0,0));
    assert(!memcmp(bitmap_dest+12,bitmap_source+16,256));
    /* A typical moving-window outline: two PATINVERTs cancel exactly. */
    assert(rg_brush_realize(&host.palette,RG_BRUSH_SOLID,0x00FFFFFFUL,
                            0,0,0,0,&solid));
    memset(pixels,0x55,sizeof(pixels));
    assert(BitBlt(&host.pdevice,3,2,0,0,0,9,1,0x005A0049UL,&solid,0));
    for(i=0;i<sizeof(pixels);++i)
        assert(pixels[i]==(i>=67u && i<76u?0xaau:0x55u));
    assert(BitBlt(&host.pdevice,3,2,0,0,0,9,1,0x005A0049UL,&solid,0));
    for(i=0;i<sizeof(pixels);++i) assert(pixels[i]==0x55u);
    /* Reproduce v0101 native Paint mask synthesis: the AND half is
     * all white; clear XOR half, then draw white into it. A GDI mono
     * DRAWMODE background of 1 is not the INDEX8 palette index 255.
     * Before v0102, these calls returned success but left XOR all zero.
     * Both a mono and a color realization must work on a mono bitmap. */
    {
        PAL_LogicalPen lp;
        PAL_LogicalBrush lb;
        RG_Pen whitepen, blackpen;
        RG_Brush whitebrush, blackbrush;
        unsigned char maskshape[12u+256u];
        memset(&lp,0,sizeof(lp)); memset(&lb,0,sizeof(lb));
        lp.width.x=1; lp.color=0x00ffffffUL;
        lb.color=0x00ffffffUL;
        assert(RealizeObject(&dest_header,1,&lp,&whitepen,0)==sizeof(whitepen));
        assert(RealizeObject(&host.pdevice,2,&lb,&whitebrush,0)==sizeof(whitebrush));
        assert(whitepen.color==255u && whitebrush.foreground==255u);
        lp.color=lb.color=0;
        assert(RealizeObject(&host.pdevice,1,&lp,&blackpen,0)==sizeof(blackpen));
        assert(RealizeObject(&dest_header,2,&lb,&blackbrush,0)==sizeof(blackbrush));
        dest_header.bmHeight=32; dest_header.bmWidthPlanes=128;
        memset(mode,0,sizeof(mode)); mode[0]=13; mode[1]=2;
        mode[2]=1; mode[4]=0;
#if defined(PAL_WIN31_BOOTTRACE)
        pal_mask_trace=1; pal_mask_serial=0; mask_object_count=0;
#endif
        assert(BitBlt(&dest_header,0,0,0,0,0,32,32,0x00000042UL,0,0));
        assert(BitBlt(&dest_header,0,0,0,0,0,3,2,0x005A0049UL,&whitebrush,mode));
        assert(bitmap_dest[12]==0xe0 && bitmap_dest[16]==0xe0);
#if defined(PAL_WIN31_BOOTTRACE)
        assert(mask_object_count==1u && mask_object_values[4]==255u &&
               mask_object_values[5]==1u && mask_object_values[1]==0xffffu);
#endif
        /* The identical PATINVERT cancels; white also works with no mode. */
        assert(BitBlt(&dest_header,0,0,0,0,0,3,2,0x005A0049UL,&whitebrush,0));
        for(i=0;i<128u;++i) assert(bitmap_dest[12+i]==0u);
        assert(BitBlt(&dest_header,0,0,0,0,0,3,2,0x005A0049UL,&whitebrush,mode));
        /* White horizontal/vertical line and rectangle with black interior. */
        pts[0].x=4; pts[0].y=0; pts[1].x=8; pts[1].y=0;
        assert(Output(&dest_header,18,2,pts,&whitepen,0,mode,0)==1u);
        assert(bitmap_dest[12]==0xef);
#if defined(PAL_WIN31_BOOTTRACE)
        assert(mask_object_values[1]==255u && mask_object_values[2]==1u &&
               mask_object_values[7]==13u && mask_object_values[8]==1u);
        pal_mask_trace=0;
#endif
        pts[0].x=8; pts[0].y=2; pts[1].x=8; pts[1].y=6;
        assert(Output(&dest_header,18,2,pts,&whitepen,0,mode,0)==1u);
        assert(bitmap_dest[12+2*4+1]==0x80 && bitmap_dest[12+5*4+1]==0x80);
        pts[0].x=16; pts[0].y=8; pts[1].x=20; pts[1].y=12;
        assert(Output(&dest_header,6,2,pts,&whitepen,&blackbrush,mode,0)==1u);
        assert(bitmap_dest[12+8*4+2]==0xf0 && bitmap_dest[12+9*4+2]==0x90);
        /* Reusing the same black pen with black bkColor must not turn it white. */
        mode[2]=0;
        pts[0].x=4; pts[0].y=0; pts[1].x=8; pts[1].y=0;
        assert(Output(&dest_header,18,2,pts,&blackpen,0,mode,0)==1u);
        assert(bitmap_dest[12]==0xe0);
        assert(BitBlt(&dest_header,0,0,0,0,0,3,2,0x005A0049UL,&blackbrush,mode));
        assert(bitmap_dest[12]==0xe0 && bitmap_dest[16]==0xe0);
        /* The actual cursor export must display the newly created XOR mask. */
        memset(maskshape,0,sizeof(maskshape));
        maskshape[4]=32; maskshape[6]=32; maskshape[8]=4;
        maskshape[10]=1; maskshape[11]=1;
        memset(maskshape+12,0xff,128);
        memcpy(maskshape+140,bitmap_dest+12,128);
        memset(pixels,0x55,sizeof(pixels));
        pal_cursor16_bind(&pal_win16_cursor,&host.device);
        MoveCursor(0,0); CheckCursor(); SetCursor(maskshape);
        assert(pixels[0]==0xaa && pixels[1]==0xaa && pixels[2]==0xaa && pixels[3]==0x55);
        SetCursor(0); assert(pixels[0]==0x55);
        pal_cursor16_unbind(&pal_win16_cursor);
        puts("PASS: actual mono PATINVERT/Output cursor-mask synthesis and SetCursor");
    }
    /* Native v0108 DRAW TEXT 0001 ... bk=0, text=1: these are
     * physical monochrome bits, not color-to-mono BitBlt matches. */
    {
        unsigned f,b,opaque_mode;
        dest_header.bmWidth=32; dest_header.bmHeight=32;
        dest_header.bmWidthBytes=4; dest_header.bmWidthPlanes=128;
        dest_header.bmBitsPixel=1;
        memset(mode,0,sizeof(mode)); mode[0]=13;
        for (f=0; f<2; ++f) for (b=0; b<2; ++b)
            for (opaque_mode=1; opaque_mode<=2; ++opaque_mode) {
                mode[1]=(short)opaque_mode;
                mode[2]=(short)b; mode[4]=(short)f;
                memset(bitmap_dest+12,b?0:255,128);
                assert(ExtTextOut(&dest_header,0,0,0,(LPSTR)str,2,
                           font_area,mode,0,0,0,0)==0x00080010UL);
                /* A begins with row 00011000. */
                assert(bitmap_dest[12]==(unsigned char)((f?0x18u:0u)|
                    ((opaque_mode==2?b:!b)?0xe7u:0u)));
                assert(bitmap_dest[12+7u*4u]==
                    (unsigned char)((opaque_mode==2?b:!b)?255u:0u));
            }
        /* White may also be represented by FF in physical drawmode. */
        mode[1]=2; mode[2]=0; mode[4]=255;
        assert(ExtTextOut(&dest_header,0,0,0,(LPSTR)str,2,
                   font_area,mode,0,0,0,0)==0x00080010UL);
        assert(bitmap_dest[12]==0x18u);
        mode[2]=255; mode[4]=0;
        assert(ExtTextOut(&dest_header,0,0,0,(LPSTR)str,2,
                   font_area,mode,0,0,0,0)==0x00080010UL);
        assert(bitmap_dest[12]==0xe7u);
        puts("PASS: mono text honors independent physical background and foreground in both modes");
    }
    /* DWORD padding, odd-width nibble decoding, logical-index preservation. */
    dest_header.bmWidth=3; dest_header.bmHeight=2;
    dest_header.bmWidthBytes=4; dest_header.bmWidthPlanes=8;
    dest_header.bmBitsPixel=8;
    memset(bitmap_dest,0xa5,sizeof(bitmap_dest));
    make_dib(3,2,4);
    for(i=0;i<16u;++i) dib_word(40+2*i,20u+i);
    memset(dib_data,0xee,sizeof(dib_data));
    dib_data[0]=0x12; dib_data[1]=0x30;
    dib_data[4]=0x45; dib_data[5]=0x60;
    assert(DeviceBitmapBits(&dest_header,0,0,2,dib_data,dib_header,0,0)==2u);
    assert(bitmap_dest[12]==24u && bitmap_dest[13]==25u && bitmap_dest[14]==26u);
    assert(bitmap_dest[16]==21u && bitmap_dest[17]==22u && bitmap_dest[18]==23u);
    assert(bitmap_dest[15]==0xa5u && bitmap_dest[19]==0xa5u);
    /* FFFF is valid only for monochrome destinations, never as an 8bpp
     * logical index. Reject before touching any pixels. */
    dib_word(40+2*2,0xffffu);
    assert(DeviceBitmapBits(&dest_header,0,0,2,dib_data,dib_header,0,0)==0u);
    assert(bitmap_dest[12]==24u && bitmap_dest[16]==21u);
    dib_word(40+2*2,22u);
    /* Invalid color-table index is rejected before any destination write. */
    dib_word(32,4); /* row 2 has indices 4,5,6 */
    assert(DeviceBitmapBits(&dest_header,0,0,2,dib_data,dib_header,0,0)==0u);
    assert(bitmap_dest[12]==24u && bitmap_dest[16]==21u);
    make_dib(3,2,8);
    for(i=0;i<256u;++i) dib_word(40+2*i,i);
#if defined(PAL_WIN31_BOOTTRACE)
    pal_save_trace=1; pal_save_serial=0; save_calls=0;
#endif
    assert(DeviceBitmapBits(&dest_header,1,0,2,dib_out,dib_header,0,0)==2u);
#if defined(PAL_WIN31_BOOTTRACE)
    assert(save_calls==1u && save_result[1]==2u && save_get[6]==8u);
    assert(save_source[1]==8u && save_buffer[1]==8u && save_buffer[4]==1u);
    assert(save_src_lo[2]==0x07e0u && save_out_lo[2]==0x07e0u);
    assert(save_src_hi[8]==0u && save_out_hi[8]==0u);
    {
        unsigned char pal[1024];
        GetPalette(0,256,pal);
        assert(save_palette[2]==256u && save_palette[3]==19u);
        assert(pal[4u*249u]==255u && pal[4u*249u+1u]==0u);
    }
#endif
    assert(dib_out[0]==21u && dib_out[1]==22u && dib_out[2]==23u && dib_out[3]==0u);
    assert(dib_out[4]==24u && dib_out[5]==25u && dib_out[6]==26u && dib_out[7]==0u);
    assert(DeviceBitmapBits(&dest_header,0,0,2,dib_out,dib_header,0,0)==2u);
    assert(bitmap_dest[12]==24u && bitmap_dest[16]==21u);
    /* Actual DDI wrappers on simulated huge selectors, including a
     * bottom-up DIB band that straddles the DDB's segment boundary. */
    memset(&dest_header,0,sizeof(dest_header));
    dest_header.bmWidth=320; dest_header.bmHeight=240;
    dest_header.bmWidthBytes=320; dest_header.bmWidthPlanes=76800UL;
    dest_header.bmPlanes=1; dest_header.bmBitsPixel=8;
    dest_header.bmBits=0x00500000UL; dest_header.bmSegmentIndex=8;
    dest_header.bmScanSegment=204; dest_header.bmFillBytes=256;
    {
        PAL_BITMAP16 color_header=dest_header;
        dest_header.bmWidth=1024; dest_header.bmHeight=520;
        dest_header.bmWidthBytes=128; dest_header.bmWidthPlanes=66560UL;
        dest_header.bmBitsPixel=1; dest_header.bmScanSegment=512;
        dest_header.bmFillBytes=0;
        memset(huge_segments,0,sizeof(huge_segments));
        mode[0]=13;
        assert(Pixel(&dest_header,1023,511,1,mode)==1UL);
        assert(Pixel(&dest_header,0,512,1,mode)==1UL);
        assert(huge_segments[0][65535]==1u && huge_segments[1][0]==128u);
        assert(Pixel(&dest_header,1023,511,0,0)==1UL);
        assert(Pixel(&dest_header,0,512,0,0)==1UL);
        assert(ScanLR(&dest_header,0,511,1,1)==1023u);
        assert(ScanLR(&dest_header,1023,512,1,3)==0u);
        dest_header=color_header;
    }
    memset(huge_segments,0xa5,sizeof(huge_segments));
    mode[0]=13;
    assert(Pixel(&dest_header,319,203,0x7a,mode)==1UL);
    assert(Pixel(&dest_header,0,204,0xb4,mode)==1UL);
    assert(huge_segments[0][65279]==0x7au && huge_segments[0][65280]==0xa5u);
    assert(huge_segments[1][0]==0xb4u && huge_segments[1][1]==0xa5u);
    assert(Pixel(&dest_header,319,203,0,0)==0x7aUL);
    assert(Pixel(&dest_header,0,204,0,0)==0xb4UL);
    assert(ScanLR(&dest_header,0,203,0x7a,1)==319u);
    assert(ScanLR(&dest_header,319,204,0xb4,3)==0u);
    assert(ScanLR(&dest_header,319,204,0x7a,3)==0xffffu);
    puts("PASS: actual Pixel/ScanLR exports, huge 1/8bpp DDB selector boundaries and padding");
    memset(huge_segments,0xa5,sizeof(huge_segments));
#if defined(PAL_WIN31_BOOTTRACE)
    pal_mask_trace=1;
    pal_mask_serial=0;
#endif
    assert(BitBlt(&dest_header,0,0,0,0,0,320,240,0x00FF0062UL,0,0));
#if defined(PAL_WIN31_BOOTTRACE)
    assert(pal_mask_serial==0u); /* no huge DDB sample */
    pal_mask_trace=0;
#endif
    assert(huge_segments[0][65279]==255u && huge_segments[1][0]==255u);
    assert(huge_segments[1][11519]==255u && huge_segments[1][11520]==0xa5u);
    assert(huge_segments[0][65280]==0xa5u);
    {
        RG_Device blockdev,*bound;
        PAL_DDIBitmapStorage bits;
        rg_u8 a[128],b[128];
        unsigned k;
        assert(pal_win16_device(&dest_header,&blockdev,&bits,&bound));
        assert(bound==&blockdev && bound->read_block && bound->write_block);
        assert(bound->vram.read_byte==pal_win16_huge_read &&
               bound->vram.write_byte==pal_win16_huge_write &&
               bound->vram_context==&bits.packed.map);
        for(k=0;k<128u;++k) a[k]=(rg_u8)(k*3u);
        bound->write_block(bound->vram_context,65240UL,a,128u);
        bound->read_block(bound->vram_context,65240UL,b,128u);
        assert(!memcmp(a,b,128u));
        assert(!memcmp(huge_segments[0]+65240u,a,40u));
        assert(!memcmp(huge_segments[1],a+40u,88u));
        for(k=65280u;k<65536UL;++k) assert(huge_segments[0][k]==0xa5u);
        puts("PASS: actual Win16 DDB block split across selector padding");
        {
            PAL_BITMAP16 saved=dest_header;
            dest_header.bmWidth=8; dest_header.bmHeight=8;
            dest_header.bmWidthBytes=8; dest_header.bmWidthPlanes=64;
            dest_header.bmPlanes=1; dest_header.bmBitsPixel=8;
            dest_header.bmBits=0x00400000UL;
            dest_header.bmSegmentIndex=0;
            assert(pal_win16_device(&dest_header,&blockdev,&bits,&bound));
            assert(bound==&blockdev && bound->vram.read_byte==pal_win16_bits_read &&
                   bound->vram.write_byte==pal_win16_bits_write &&
                   bound->vram_context==&bits.packed.map &&
                   bound->read_block==pal_win16_bits_read_block &&
                   bound->write_block==pal_win16_bits_write_block);
            assert(pal_win16_device(&host.pdevice,&blockdev,&bits,&bound));
            assert(bound==&host.device);
            /* A 4-plane DDB cannot be used in this INDEX8 session. */
            dest_header.bmPlanes=4; dest_header.bmBitsPixel=1;
            assert(!pal_win16_device(&dest_header,&blockdev,&bits,&bound));
            assert(bound==&host.device);
            dest_header=saved;
            puts("PASS: shared native target binding, screen identity, packed fast callbacks and profile refusal");
        }
    }
    huge_segments[0][64960]=17u;
    huge_segments[1][0]=31u;
    assert(BitBlt(&dest_header,0,204,&dest_header,0,203,1,2,
                  0x00CC0020UL,0,0));
    assert(huge_segments[1][0]==17u && huge_segments[1][320]==31u);
    {
        PAL_BITMAP16 saved_src=source_header, saved_dst=dest_header;
        unsigned char before[32];
        /* Different headers, same huge storage: must copy backwards
         * across the selector boundary, just like a same-token copy. */
        source_header=dest_header;
        huge_segments[0][64960]=19u; huge_segments[1][0]=37u;
        assert(BitBlt(&dest_header,0,204,&source_header,0,203,1,2,
                     0x00CC0020UL,0,0));
        assert(huge_segments[1][0]==19u && huge_segments[1][320]==37u);
        source_header.bmWidth=319;
        assert(!BitBlt(&dest_header,0,204,&source_header,0,203,1,2,
                     0x00CC0020UL,0,0));
        assert(huge_segments[1][0]==19u && huge_segments[1][320]==37u);
        /* A different base selector inside a huge allocation is not
         * independent RAM. Refuse before copying either operand. */
        source_header.bmWidth=8; source_header.bmHeight=2;
        source_header.bmWidthBytes=8; source_header.bmWidthPlanes=16;
        source_header.bmBits=0x00580000UL; source_header.bmSegmentIndex=0;
        assert(!BitBlt(&dest_header,0,204,&source_header,0,0,8,2,
                     0x00CC0020UL,0,0));
        assert(huge_segments[1][0]==19u && huge_segments[1][320]==37u);
        /* Identical small views normalize; conflicting partial spans
         * refuse; adjacent spans in the same selector remain valid. */
        dest_header=source_header; dest_header.bmBits=0x00400000UL;
        source_header=dest_header;
        for(i=0;i<32u;++i) bitmap_dest[i]=(unsigned char)i;
        assert(BitBlt(&dest_header,1,0,&source_header,0,0,7,1,
                     0x00CC0020UL,0,0));
        for(i=1;i<8u;++i) assert(bitmap_dest[i]==i-1u);
        memcpy(before,bitmap_dest,sizeof(before));
        source_header.bmBits+=2;
        assert(!BitBlt(&dest_header,0,0,&source_header,0,0,8,2,
                     0x00CC0020UL,0,0));
        assert(!memcmp(before,bitmap_dest,sizeof(before)));
        source_header.bmBits=0x00400010UL;
        assert(BitBlt(&dest_header,0,0,&source_header,0,0,8,2,
                     0x00CC0020UL,0,0));
        assert(!memcmp(bitmap_dest,before+16,16));
        assert(!memcmp(bitmap_dest+16,before+16,16));
        source_header=saved_src; dest_header=saved_dst;
        puts("PASS: shared alias normalization in actual BitBlt, huge crossing, conflicting views and adjacent selector spans");
    }
    {
        unsigned char band[640], out[640];
        make_dib(320,240,8);
        for(i=0;i<256u;++i) dib_word(40+2*i,i);
        memset(band,41,320); memset(band+320,73,320);
        assert(DeviceBitmapBits(&dest_header,0,35,2,band,dib_header,0,0)==2u);
        assert(huge_segments[1][0]==41u && huge_segments[0][64960]==73u);
        assert(DeviceBitmapBits(&dest_header,1,35,2,out,dib_header,0,0)==2u);
        assert(!memcmp(band,out,sizeof(band)));
        assert(huge_segments[0][65280]==0xa5u);
    }
#if defined(PAL_WIN31_BOOTTRACE)
    assert(save_source[1]==8u && save_source[5]==8u);
    assert(save_src_lo[3]==0x0200u && save_src_lo[5]==0x0200u);
    assert(save_out_lo[3]==0x0200u && save_out_lo[5]==0x0200u);
    /* The full 76,800-byte request must not touch this tiny buffer. */
    assert(DeviceBitmapBits(&dest_header,1,0,240,dib_out,dib_header,0,0)==0xffffu);
    assert(save_buffer[1]==11264u && save_buffer[2]==1u && !save_buffer[4]);
    assert(save_result[1]==0xffffu);
    assert(DeviceBitmapBits(&dest_header,1,0,0,0,dib_header,0,0)==1u);
    assert(save_get[4]==0u && save_result[1]==1u);
    pal_save_serial=PAL_SAVE_TRACE_MAX; pal_save_dropped=0;
    i=save_calls;
    assert(DeviceBitmapBits(&dest_header,1,0,0,0,dib_header,0,0)==1u);
    assert(save_calls==i && pal_save_dropped==1u);
    pal_save_trace=0;
    assert(DeviceBitmapBits(&dest_header,1,0,0,0,dib_header,0,0)==1u);
    assert(save_calls==i && pal_save_dropped==1u);
    puts("PASS: export trace color sets, palette, huge band, refused full buffer, size query and budget");
#endif
    /* 300x400 native-shaped export: DDB segment padding differs from
     * packed DIB bytes, including a scan split inside the row. */
    {
        unsigned row,col,at,seg;
        unsigned long pos;
        unsigned char *raw;
        dest_header.bmWidth=300; dest_header.bmHeight=400;
        dest_header.bmWidthBytes=300; dest_header.bmWidthPlanes=120000UL;
        dest_header.bmScanSegment=218; dest_header.bmFillBytes=136;
        memset(huge_segments,0xa5,sizeof(huge_segments));
        for(row=0;row<400u;++row) for(col=0;col<300u;++col)
            huge_segments[row/218u][(row%218u)*300u+col]=
                (unsigned char)((row*3u+col)%256u);
        make_dib(300,400,8);
        for(i=0;i<256u;++i) dib_word(40+2*i,i);
        raw_offset=65520u; raw=raw_segments[0]+raw_offset;
        memset(raw_segments,0xee,sizeof(raw_segments));
        raw_write_checks=raw_read_checks=0;
        raw_bad=1;
        assert(DeviceBitmapBits(&dest_header,1,0,400,raw,dib_header,0,0)==0xffffu);
        assert(raw_write_checks==1u && raw[0]==0xeeu);
        raw_bad=0; raw_selector=0xfff8u;
        assert(DeviceBitmapBits(&dest_header,1,0,400,raw,dib_header,0,0)==0xffffu);
        assert(raw_write_checks==1u);
        raw_selector=0x70u; raw_flags=0;
        assert(DeviceBitmapBits(&dest_header,1,0,400,raw,dib_header,0,0)==0xffffu);
        assert(raw_write_checks==1u);
        raw_flags=1UL;
#if defined(PAL_WIN31_BOOTTRACE)
        pal_save_trace=1; pal_save_serial=0;
#endif
        assert(DeviceBitmapBits(&dest_header,1,0,400,raw,dib_header,0,0)==400u);
        assert(raw_write_checks==2u);
        for(row=0;row<400u;++row) for(col=0;col<300u;++col) {
            pos=(unsigned long)raw_offset+row*300UL+col;
            seg=(unsigned)(pos>>16); at=(unsigned)(pos&65535UL);
            assert(raw_segments[seg][at]==(unsigned char)(((399u-row)*3u+col)%256u));
        }
        assert(raw_segments[0][raw_offset-1u]==0xeeu);
        pos=(unsigned long)raw_offset+120000UL;
        assert(raw_segments[pos>>16][pos&65535UL]==0xeeu);
#if defined(PAL_WIN31_BOOTTRACE)
        assert(save_result[1]==400u && save_buffer[2]==1u && !save_buffer[4]);
        for(i=1;i<=8u;++i) assert(save_src_lo[i]==0xffffu && save_out_hi[i]==0xffffu);
        pal_save_trace=0;
#endif
        memset(huge_segments,0xa5,sizeof(huge_segments));
        assert(DeviceBitmapBits(&dest_header,0,0,400,raw,dib_header,0,0)==400u);
        assert(raw_read_checks==1u);
        for(row=0;row<400u;++row) for(col=0;col<300u;++col)
            assert(huge_segments[row/218u][(row%218u)*300u+col]==
                (unsigned char)((row*3u+col)%256u));
        assert(huge_segments[0][65400]==0xa5u);
        assert(huge_segments[1][54600]==0xa5u);
        /* Native request uses offset zero. Verify every byte again,
         * then a packed 4bpp export with two padding bytes per row. */
        raw_offset=0; raw=raw_segments[0];
        memset(raw_segments,0xee,sizeof(raw_segments));
        assert(DeviceBitmapBits(&dest_header,1,0,400,raw,dib_header,0,0)==400u);
        for(row=0;row<400u;++row) for(col=0;col<300u;++col) {
            pos=row*300UL+col;
            assert(raw_segments[pos>>16][pos&65535UL]==
                (unsigned char)(((399u-row)*3u+col)%256u));
        }
        assert(raw_segments[1][120000UL-65536UL]==0xeeu);
        {
            unsigned char trans4[256];
            for(i=0;i<256u;++i) trans4[i]=(unsigned char)(i&15u);
            make_dib(300,400,4);
            raw_offset=65520u; raw=raw_segments[0]+raw_offset;
            memset(raw_segments,0xee,sizeof(raw_segments));
            assert(DeviceBitmapBits(&dest_header,1,0,400,raw,dib_header,0,trans4)==400u);
            for(row=0;row<400u;++row) for(col=0;col<152u;++col) {
                unsigned expected=0;
                if(col<150u) {
                    unsigned v=((399u-row)*3u+col*2u)&15u;
                    expected=(v<<4)|((v+1u)&15u);
                }
                pos=(unsigned long)raw_offset+row*152UL+col;
                assert(raw_segments[pos>>16][pos&65535UL]==expected);
            }
            assert(raw_segments[0][raw_offset-1u]==0xeeu);
            pos=(unsigned long)raw_offset+60800UL;
            assert(raw_segments[pos>>16][pos&65535UL]==0xeeu);
        }
        raw_offset=0;
        puts("PASS: 120000-byte huge DIB export/import, all 256 indices, packed output, split rows, guards and DDB padding");
    }
    puts("PASS: actual BitBlt and DIB band wrappers across huge DDB selectors");
#if defined(PAL_WIN31_BOOTTRACE)
    /* A 14x13 glyph in a 128-pixel-wide 1bpp sheet: prior mask trace
     * skipped the entire source due to its width. Use non-byte-aligned
     * source X, different foreground/background, no VRAM sampling. */
    memset(&source_header,0,sizeof(source_header));
    source_header.bmWidth=128; source_header.bmHeight=13;
    source_header.bmWidthBytes=16; source_header.bmWidthPlanes=208;
    source_header.bmPlanes=1; source_header.bmBitsPixel=1;
    source_header.bmBits=0x00300010UL;
    memset(bitmap_source+16,0,208);
    bitmap_source[17]=2u; /* pixel x=14, y=0 */
    memset(pixels,0x55,sizeof(pixels));
    mode[2]=255; mode[3]=0; mode[4]=0; mode[5]=0;
    pal_mask_trace=0; pal_render_trace=0; pal_control_trace=1;
    pal_control_serial=pal_control_dropped=0;
    assert(BitBlt(&host.pdevice,0,0,&source_header,14,0,14,13,
                  0x00CC0020UL,0,mode));
    assert(ctrl_calls==1u && ctrl_op==1u && ctrl_result==1u);
    assert(ctrl_src[1]==1u && ctrl_src[2]==128u && ctrl_src[4]==1u &&
           ctrl_src[6]==0u && ctrl_src[7]==1u && ctrl_src[8]==0u && ctrl_src[9]==1u);
    assert(ctrl_dst[1]==2u && ctrl_dst[7]==0xffffu);
    assert(ctrl_mode_calls==1u && ctrl_mode[1]==255u && ctrl_mode[3]==0u);
    assert(pixels[0]==255u && pixels[1]==0u && pixels[14]==0x55u);
    memset(&dest_header,0,sizeof(dest_header));
    dest_header.bmWidth=14; dest_header.bmHeight=13;
    dest_header.bmWidthBytes=2; dest_header.bmWidthPlanes=26;
    dest_header.bmPlanes=1; dest_header.bmBitsPixel=1;
    dest_header.bmBits=0x0040000cUL;
    memset(bitmap_dest+12,0,26);
    assert(BitBlt(&dest_header,0,0,&source_header,14,0,14,13,0x00CC0020UL,0,0));
    assert(ctrl_after[7]==1u && ctrl_after[10]==ctrl_src[10] && ctrl_after[11]==ctrl_src[11]);
    /* Native trace 0042: nonempty mono atlas, bg FF/fg 00, B8.
     * A mixed-bit solid pattern must replace zero-source pixels and
     * preserve one-source pixels. This failed with v0103. */
    solid.foreground=0x3cu;
    memset(pixels,0x55,sizeof(pixels));
    assert(BitBlt(&host.pdevice,0,0,&source_header,14,0,14,13,0x00B8074AUL,&solid,mode));
    assert(ctrl_result==1u && pixels[0]==0x55u && pixels[1]==0x3cu && pixels[14]==0x55u);
    assert(!BitBlt(&host.pdevice,0,0,&source_header,14,0,14,13,0x00B8074AUL,0,mode));
    assert(ctrl_result==0u && pixels[1]==0x3cu);
    solid.style=RG_BRUSH_HATCHED;
    assert(!BitBlt(&host.pdevice,0,0,&source_header,14,0,14,13,0x00B8074AUL,&solid,mode));
    assert(ctrl_result==0u && pixels[1]==0x3cu);
    solid.style=RG_BRUSH_SOLID;
    assert(BitBlt(&host.pdevice,0,0,&host.pdevice,1,0,2,1,0x00B8074AUL,&solid,0));
    assert(pixels[0]==((0x55u&0x3cu)|(0x3cu&~0x3cu)));

    /* Source-independent operation must not read the supplied source. */
    assert(BitBlt(&host.pdevice,0,0,(LPVOID)1,0,0,14,13,0x00FF0062UL,0,0));
    assert(ctrl_src[1]==0u && ctrl_result==1u);
    pal_control_serial=PAL_CONTROL_TRACE_MAX;
    assert(BitBlt(&host.pdevice,0,0,0,0,0,14,13,0x00000042UL,0,0));
    assert(pal_control_dropped==1u && ctrl_calls==6u);
    pal_control_trace=0;
    assert(BitBlt(&host.pdevice,0,0,0,0,0,14,13,0x00FF0062UL,0,0));
    assert(pal_control_dropped==1u && ctrl_calls==6u);
    puts("PASS: control glyph region, wide source, screen/memory, mixed colors, ternary B8, invalid brush refusal, budget and quiet switch");
#endif
    /* Reproduce the user's 300x300 black canvas with correct explicit
     * Win16 input colors. Establish whether the raster layer itself
     * loses red/cyan. Cross the 218-row DDB segment boundary. */
    {
        PAL_LogicalPen lp;
        PAL_LogicalBrush lb;
        RG_Pen cyanpen,redpen;
        RG_Brush redbrush;
        DWORD redindex=0,cyanindex=0,blackindex=123;
        unsigned char *row;
        memset(&dest_header,0,sizeof(dest_header));
        dest_header.bmWidth=300; dest_header.bmHeight=300;
        dest_header.bmWidthBytes=300; dest_header.bmWidthPlanes=90000UL;
        dest_header.bmPlanes=1; dest_header.bmBitsPixel=8;
        dest_header.bmBits=0x00500000UL; dest_header.bmSegmentIndex=8;
        dest_header.bmScanSegment=218; dest_header.bmFillBytes=136;
        memset(huge_segments,0,sizeof(huge_segments));
        memset(&lp,0,sizeof(lp)); memset(&lb,0,sizeof(lb));
#if defined(PAL_WIN31_BOOTTRACE)
        pal_draw_trace=1;
        memset(pal_draw_count,0,sizeof(pal_draw_count));
        memset(pal_draw_dropped,0,sizeof(pal_draw_dropped));
#endif
        assert(ColorInfo(&dest_header,0x000000ffUL,&redindex)==0x000000ffUL);
        assert(ColorInfo(&dest_header,0x00ffff00UL,&cyanindex)==0x00ffff00UL);
        assert(ColorInfo(&dest_header,0,&blackindex)==0 && blackindex==0);
        assert(redindex==249u && cyanindex==254u);
#if defined(PAL_WIN31_BOOTTRACE)
        assert(draw_color[0]==0x208u && draw_color[6]==0);
#endif
        /* Exact v0107 failing GDI inputs: PS_INSIDEFRAME, width 2.
         * GDI owns wide-line simulation. Both size query and actual
         * realization must succeed and retain the requested color. */
        lp.style=6; lp.width.x=2; lp.color=0x00ffff00UL;
        assert(RealizeObject(&host.pdevice,1,&lp,0,0)==sizeof(cyanpen));
        assert(RealizeObject(&host.pdevice,1,&lp,&cyanpen,0)==sizeof(cyanpen));
        assert(RealizeObject(&dest_header,1,&lp,0,0)==sizeof(cyanpen));
        assert(RealizeObject(&dest_header,1,&lp,&cyanpen,0)==sizeof(cyanpen));
        lp.color=0x000000ffUL;
        assert(RealizeObject(&host.pdevice,1,&lp,0,0)==sizeof(redpen));
        assert(RealizeObject(&host.pdevice,1,&lp,&redpen,0)==sizeof(redpen));
        assert(RealizeObject(&dest_header,1,&lp,&redpen,0)==sizeof(redpen));
        assert(cyanpen.style==RG_PEN_SOLID && cyanpen.width==1u);
        assert(redpen.style==RG_PEN_SOLID && redpen.width==1u);
        lp.style=7;
        assert(RealizeObject(&host.pdevice,1,&lp,0,0)==0);
        lp.style=6;
        lb.color=0x000000ffUL;
        assert(RealizeObject(&dest_header,2,&lb,&redbrush,0)==sizeof(redbrush));
        assert(cyanpen.color==254u && redpen.color==249u && redbrush.foreground==249u);
#if defined(PAL_WIN31_BOOTTRACE)
        assert(draw_realize[0]==0x208u && draw_realize[6]==249u);
#endif
        memset(mode,0,sizeof(mode)); mode[0]=13; mode[1]=2;
        mode[2]=0; mode[4]=(short)redindex;
        mode[12]=0; mode[13]=0; mode[14]=255; mode[15]=0;
        pts[0].x=5;pts[0].y=216;pts[1].x=15;pts[1].y=222;
        assert(Output(&dest_header,6,2,pts,&cyanpen,&redbrush,mode,0)==1u);
        assert(huge_segments[0][216u*300u+5u]==254u);
        assert(huge_segments[1][5u]==254u && huge_segments[1][6u]==249u);
        assert(huge_segments[1][14u]==254u);
#if defined(PAL_WIN31_BOOTTRACE)
        assert(draw_output[0]==0x208u && draw_output[5]==254u && draw_output[7]==249u);
        assert(Output(&dest_header,6,2,pts,&cyanpen,&redbrush,mode,0)==1u);
        assert(pal_draw_count[1]==1u);
#endif
        pts[0].x=20;pts[0].y=218;pts[1].x=25;pts[1].y=218;
        assert(Output(&dest_header,18,2,pts,&redpen,0,mode,0)==1u);
        assert(huge_segments[1][20]==249u && huge_segments[1][24]==249u);
        assert(ExtTextOut(&dest_header,30,218,0,(LPSTR)str,2,font_area,mode,0,0,0,0)==0x00080010UL);
        row=huge_segments[1];
        assert(row[30]==0u && row[33]==249u && row[34]==249u);
#if defined(PAL_WIN31_BOOTTRACE)
        assert(draw_text[0]==0x208u && draw_text[5]==0u && draw_text[7]==249u);
        assert(draw_logical[0]==0x208u && draw_logical[5]==249u &&
               draw_logical[9]==255u && draw_logical[10]==0u);
#endif
        assert(BitBlt(&dest_header,50,219,0,0,0,5,1,0x00f00021UL,&redbrush,0));
        assert(huge_segments[1][350]==249u);
#if defined(PAL_WIN31_BOOTTRACE)
        assert(draw_blt[0]==0x208u && draw_blt[2]==0xf0u && draw_blt[5]==249u);
        /* Budgets independent; duplicate records don't consume quota. */
        pal_draw_count[1]=PAL_DRAW_TRACE_MAX;
        assert(Output(&dest_header,18,2,pts,&cyanpen,0,mode,0)==1u);
        assert(pal_draw_dropped[1]==1u);
        pal_draw_trace=0;
        assert(Output(&dest_header,18,2,pts,&cyanpen,0,mode,0)==1u);
        assert(pal_draw_dropped[1]==1u);
#endif
        puts("PASS: native-shaped 300x300 color pen, brush, text, fill and deduplicated trace");
    }
    /* GDI BS_PATTERN carries a FAR pointer to a bitmap, not a COLORREF.
     * Realize into owned storage, then apply draw-time color and phase. */
    {
        PAL_LogicalBrush lb;
        RG_Brush tilebrush;
        unsigned x,y,op,k,expected,pval,sval,dval;
        memset(&lb,0,sizeof(lb));
        memset(&pattern_header,0,sizeof(pattern_header));
        pattern_header.bmWidth=8; pattern_header.bmHeight=8;
        pattern_header.bmWidthBytes=2; pattern_header.bmPlanes=1;
        pattern_header.bmBitsPixel=1; pattern_header.bmBits=0x00980000UL;
        for(y=0;y<8u;++y) { pattern_bytes[y*2u]=0xAAu; pattern_bytes[y*2u+1u]=0xffu; }
        lb.style=RG_BRUSH_PATTERN; lb.color=0x00900000UL;
        assert(RealizeObject(&host.pdevice,2,&lb,0,0)==sizeof(tilebrush));
        assert(RealizeObject(&host.pdevice,2,&lb,&tilebrush,0x00030002UL)==sizeof(tilebrush));
        assert(tilebrush.pattern_depth==1 && tilebrush.tile[0]==1 && tilebrush.tile[1]==0);
        memset(pattern_bytes,0,sizeof(pattern_bytes)); /* snapshot, no borrowed pointer */
        memset(mode,0,sizeof(mode)); mode[0]=13; mode[1]=2; mode[2]=254; mode[4]=249;
        assert(BitBlt(&host.pdevice,2,3,0,0,0,10,4,0x00f00021UL,&tilebrush,mode));
        for(y=3;y<7u;++y) for(x=2;x<12u;++x)
            assert(pixels[y*32u+x]==((x-2u)%2u?249u:254u));
        mode[2]=249; mode[4]=254;
        assert(BitBlt(&host.pdevice,2,3,0,0,0,10,4,0x00f00021UL,&tilebrush,mode));
        assert(pixels[3*32+2]==249 && pixels[3*32+3]==254);
        assert(!BitBlt(&host.pdevice,2,3,0,0,0,1,1,0x00f00021UL,&tilebrush,0));
        pattern_header.bmBitsPixel=8; pattern_header.bmWidthBytes=8;
        for(y=0;y<8u;++y) for(x=0;x<8u;++x)
            pattern_bytes[y*8u+x]=(rg_u8)(17u*y+x);
        assert(RealizeObject(&host.pdevice,2,&lb,&tilebrush,0)==sizeof(tilebrush));
        assert(tilebrush.pattern_depth==8 && tilebrush.tile[63]==126);
        /* Test every truth table independently, with changing S/P/D. */
        for(op=0;op<256u;++op) {
            for(x=0;x<8u;++x) {pixels[4*32+x]=(rg_u8)(0x53u+x*17u);pixels[5*32+x]=(rg_u8)(0x96u-x*11u);}
            assert(BitBlt(&host.pdevice,0,5,&host.pdevice,0,4,8,1,(DWORD)op<<16,&tilebrush,0));
            for(x=0;x<8u;++x) {
                pval=85u+x; sval=0x53u+x*17u; dval=0x96u-x*11u; expected=0;
                for(k=0;k<8u;++k)
                    expected|=((op>>((((pval>>k)&1u)<<2)|(((sval>>k)&1u)<<1)|((dval>>k)&1u)))&1u)<<k;
                assert(pixels[5*32+x]==expected);
            }
        }
        /* Native trace included E2 (mono mask plus brush): use actual
         * red/cyan tile colors with a one-bit source and huge DDB target. */
        memset(&source_header,0,sizeof(source_header));
        source_header.bmWidth=8; source_header.bmHeight=8;
        source_header.bmWidthBytes=2; source_header.bmWidthPlanes=16;
        source_header.bmPlanes=1; source_header.bmBitsPixel=1;
        source_header.bmBits=0x00300000UL;
        for(y=0;y<8u;++y) {bitmap_source[y*2u]=0xAAu;bitmap_source[y*2u+1u]=0;}
        for(y=0;y<8u;++y) for(x=0;x<8u;++x)
            pattern_bytes[y*8u+x]=(rg_u8)(y&1u?249u:254u);
        assert(RealizeObject(&dest_header,2,&lb,&tilebrush,0)==sizeof(tilebrush));
        mode[2]=255; mode[4]=0;
        memset(huge_segments,0,sizeof(huge_segments));
        assert(BitBlt(&dest_header,0,216,&source_header,0,0,8,8,0x00e20746UL,&tilebrush,mode));
        for(y=0;y<8u;++y) for(x=0;x<8u;++x) {
            rg_u8 *row=y<2u?huge_segments[0]+(216u+y)*300u:huge_segments[1]+(y-2u)*300u;
            assert(row[x]==(x&1u?0u:(y&1u?249u:254u)));
        }
        /* Re-realize original color pattern. */
        for(y=0;y<8u;++y) for(x=0;x<8u;++x)
            pattern_bytes[y*8u+x]=(rg_u8)(17u*y+x);
        assert(RealizeObject(&host.pdevice,2,&lb,&tilebrush,0)==sizeof(tilebrush));
        /* Common shape rasterizer uses the same absolute pattern phase. */
        pts[0].x=3; pts[0].y=7; pts[1].x=13; pts[1].y=12;
        assert(Output(&host.pdevice,6,2,pts,0,&tilebrush,mode,0)==1u);
        for(y=7;y<12u;++y) for(x=3;x<13u;++x)
            assert(pixels[y*32u+x]==17u*(y&7u)+(x&7u));
        pattern_header.bmWidth=7;
        assert(RealizeObject(&host.pdevice,2,&lb,&tilebrush,0)==0);
        puts("PASS: actual Win16 mono/color bitmap brush, owned tile, origin, draw colors, 256 ROP3 and patterned Output");
    }
    /* Paintbrush's native sequence: black mono mask, DKGRAY brush
     * scanlines, then E2 with a physical color pattern on screen. The
     * old nearest-color realization collapses RGB(64,64,64) to black. */
    {
        PAL_LogicalBrush lb;
        RG_Brush gray, color_tile;
        unsigned x,y,n,fg;
        unsigned char saved_mask[16];
        memset(&source_header,0,sizeof(source_header));
        source_header.bmWidth=8; source_header.bmHeight=8;
        source_header.bmWidthBytes=2; source_header.bmWidthPlanes=16;
        source_header.bmPlanes=1; source_header.bmBitsPixel=1;
        source_header.bmBits=0x00300010UL;
        memset(&lb,0,sizeof(lb)); lb.color=0x00404040UL;
        assert(RealizeObject(&source_header,2,&lb,0,0)==sizeof(gray));
        assert(RealizeObject(&source_header,2,&lb,&gray,0)==sizeof(gray));
        assert(gray.style==RG_BRUSH_SOLID && gray.foreground==0u);
        memset(mode,0,sizeof(mode)); mode[0]=13; mode[1]=2;
        mode[2]=1; mode[4]=0;
        memset(bitmap_source,0x5a,sizeof(bitmap_source));
        assert(BitBlt(&source_header,0,0,0,0,0,8,8,0x00000042UL,0,0));
        for(y=0;y<8u;++y) {
            pts[0].x=0; pts[0].y=(short)y; pts[1].x=0; pts[1].y=8;
            assert(Output(&source_header,4,2,pts,0,&gray,mode,0)==1u);
        }
        n=0;
        for(y=0;y<8u;++y) {
            for(x=0;x<8u;++x) n+=(bitmap_source[16+2*y]>>(7u-x))&1u;
            assert(bitmap_source[17+2*y]==0x5au);
        }
        assert(n==16u); /* 25% coverage, never an empty mask */
        memcpy(saved_mask,bitmap_source+16,16);
        assert(bitmap_source[15]==0x5au && bitmap_source[32]==0x5au);
        /* The same cached brush on a color destination is still solid. */
        memset(pixels,0x5a,sizeof(pixels));
        assert(BitBlt(&host.pdevice,0,0,0,0,0,8,8,0x00f00021UL,&gray,0));
        for(y=0;y<8u;++y) for(x=0;x<8u;++x) assert(pixels[y*32+x]==0);
        /* PATCOPY and scanline realization produce identical mono dots;
         * no DRAWMODE is needed for this physical dither. */
        assert(BitBlt(&source_header,0,0,0,0,0,8,8,0x00f00021UL,&gray,0));
        assert(!memcmp(saved_mask,bitmap_source+16,16));
        /* E2 is S ? P : D. Native mono expansion is text=0,bg=255. */
        memset(&pattern_header,0,sizeof(pattern_header));
        pattern_header.bmWidth=8; pattern_header.bmHeight=8;
        pattern_header.bmWidthBytes=8; pattern_header.bmPlanes=1;
        pattern_header.bmBitsPixel=8; pattern_header.bmBits=0x00980000UL;
        lb.style=RG_BRUSH_PATTERN; lb.color=0x00900000UL;
        mode[2]=255; mode[4]=0;
        for(fg=249u;fg<=255u;fg+=6u) {
            memset(pattern_bytes,(int)fg,64);
            assert(RealizeObject(&host.pdevice,2,&lb,&color_tile,0)==sizeof(color_tile));
            memset(pixels,0x12,sizeof(pixels));
            assert(BitBlt(&host.pdevice,2,3,&source_header,0,0,8,8,0x00e20746UL,&color_tile,mode));
            n=0;
            for(y=0;y<24u;++y) for(x=0;x<32u;++x) {
                unsigned active=x>=2u && x<10u && y>=3u && y<11u &&
                    ((saved_mask[2*(y-3u)]>>(9u-x))&1u);
                assert(pixels[y*32+x]==(active?fg:0x12u));
                n+=active;
            }
            assert(n==16u);
        }
        /* A nonzero origin is stable across split scanlines and PatBlt. */
        lb.style=RG_BRUSH_SOLID; lb.color=0x00808080UL;
        assert(RealizeObject(&host.pdevice,2,&lb,&gray,0x00030002UL)==sizeof(gray));
        assert(BitBlt(&source_header,0,0,0,0,0,8,8,0x00f00021UL,&gray,0));
        memcpy(saved_mask,bitmap_source+16,16);
        n=0;
        for(y=0;y<8u;++y) for(x=0;x<8u;++x) n+=(saved_mask[y*2u]>>(7u-x))&1u;
        assert(n==32u);
        assert(BitBlt(&source_header,0,0,0,0,0,8,8,0x00000042UL,0,0));
        for(y=0;y<8u;++y) {
            pts[0].y=(short)y; pts[1].x=0; pts[1].y=3;
            assert(Output(&source_header,4,2,pts,0,&gray,mode,0)==1u);
            pts[1].x=3; pts[1].y=8;
            assert(Output(&source_header,4,2,pts,0,&gray,mode,0)==1u);
        }
        assert(!memcmp(saved_mask,bitmap_source+16,16));
        puts("PASS: logical monochrome brush dithering, cached cross-target reuse, split spans and red/white E2 spray-mask replay");
    }
    /* Compare the actual native export against the prior realization
     * contract for all grayscale RGB and logical palette indices. */
    {
        PAL_LogicalPen lp;
        PAL_LogicalBrush lb;
        RG_Pen pen,expected_pen;
        RG_Brush brush,expected_brush;
        LPVOID target;
        unsigned i,bg,style;
        memset(&lp,0,sizeof(lp)); memset(&lb,0,sizeof(lb));
        for(i=0;i<512u;++i) {
            target=i&1u?(LPVOID)&source_header:(LPVOID)&host.pdevice;
            lp.style=(unsigned short)(i%7u); lp.width.x=7;
            lp.color=i<256u?(PAL_U32)i*0x010101UL:0xff000000UL|(i-256u);
            assert(rg_pen_realize(&host.palette,lp.style,lp.width.x,lp.color,&expected_pen));
            assert(RealizeObject(target,1,&lp,0,0)==sizeof(pen));
            assert(RealizeObject(target,1,&lp,&pen,0)==sizeof(pen));
            assert(!memcmp(&pen,&expected_pen,sizeof(pen)));
            for(style=0;style<=RG_BRUSH_HATCHED;++style) {
                lb.style=(PAL_U16)style; lb.color=lp.color;
                lb.hatch=(PAL_U16)(i%6u);
                lb.background=0xff000000UL|(i&255u);
                assert(pal_object_background(&host.palette,lb.background,&bg));
                assert(rg_brush_realize(&host.palette,style,lb.color,bg,
                                       lb.hatch,2,3,&expected_brush));
                if(style==RG_BRUSH_SOLID && i<256u)
                    expected_brush.tile[0]=lb.color|PAL_SOLID_RGB_TAG;
                assert(RealizeObject(target,2,&lb,0,0x00030002UL)==sizeof(brush));
                assert(RealizeObject(target,2,&lb,&brush,0x00030002UL)==sizeof(brush));
                assert(!memcmp(&brush,&expected_brush,sizeof(brush)));
            }
        }
        memset(&pen,0x5a,sizeof(pen)); expected_pen=pen;
        memset(&brush,0x5a,sizeof(brush)); expected_brush=brush;
        lp.style=7u; lb.style=RG_BRUSH_HATCHED; lb.background=256UL;
        assert(!RealizeObject(&host.pdevice,1,&lp,0,0));
        assert(!RealizeObject(&host.pdevice,1,&lp,&pen,0));
        assert(!RealizeObject(&host.pdevice,2,&lb,0,0));
        assert(!RealizeObject(&host.pdevice,2,&lb,&brush,0));
        lb.background=0; lb.hatch=6u;
        assert(!RealizeObject(&host.pdevice,2,&lb,&brush,0));
        lp.style=RG_PEN_SOLID; lp.color=0xff000100UL;
        assert(!RealizeObject(&host.pdevice,1,&lp,&pen,0));
        lb.style=RG_BRUSH_SOLID; lb.color=lp.color;
        assert(!RealizeObject(&host.pdevice,2,&lb,&brush,0));
        assert(!memcmp(&pen,&expected_pen,sizeof(pen)));
        assert(!memcmp(&brush,&expected_brush,sizeof(brush)));
        assert(RealizeObject(&host.pdevice,-1,0,0,0)==1u);
        assert(RealizeObject(&host.pdevice,-2,0,0,0)==1u);
        puts("PASS: native shared realization, 2048 pen/brush cases, size queries, cached bytes and atomic refusal");
    }
#if defined(PAL_WIN31_BOOTTRACE)
    /* Exact aggregation and zero/one geometry in real wrapper calls. */
    {
        unsigned k,v[PAL_OP_FIELDS]={0,0,0,0,0,0,0,0};
        pal_op_trace=1;
        for (k=0;k<PAL_OP_KINDS;++k) pal_op_used[k]=pal_op_dropped[k]=0;
        assert(BitBlt(&host.pdevice,0,0,0,0,0,1,1,0x00ff0062UL,0,0));
        assert(BitBlt(&host.pdevice,2,3,0,0,0,1,1,0x00ff0062UL,0,0));
        assert(pal_op_used[0]==1u && pal_op_records[0][0].calls==2u);
        assert(pal_op_records[0][0].key[0]==0x100u &&
               pal_op_records[0][0].key[1]==0u &&
               pal_op_records[0][0].key[2]==255u &&
               pal_op_records[0][0].key[3]==1u);
        assert(!BitBlt(0,0,0,0,0,0,1,1,0x00cc0020UL,0,0));
        assert(pal_op_used[0]==2u && pal_op_records[0][1].key[7]==0u);
        pts[0].x=0; pts[0].y=0; pts[1].x=2; pts[1].y=2;
        assert(Output(&host.pdevice,4,2,pts,0,&solid,mode,0)==1u);
        pts[1].y=3;
        assert(Output(&host.pdevice,4,2,pts,0,&solid,mode,0)==1u);
        assert(pal_op_used[1]==2u && pal_op_records[1][0].key[4]==0u &&
               pal_op_records[1][0].key[5]==0u &&
               pal_op_records[1][1].key[4]==1u &&
               pal_op_records[1][1].key[5]==1u);
        assert(Output(&host.pdevice,18,2,pts,0,0,mode,0)==1u);
        assert(Output(0,4,2,0,0,0,0,0)==0xffffu);
        assert(pal_op_used[1]==4u && pal_op_records[1][3].key[7]==0xffffu);
        assert(DeviceBitmapBits(0,0,0,0,0,0,0,0)==0u);
        assert(pal_op_used[2]==1u && pal_op_records[2][0].key[7]==0u);
        pal_op_dump();
        assert(op_rows==7u && op_coverage==3u && op_last[0]==2u);
        pal_op_records[0][0].calls=65535u;
        assert(BitBlt(&host.pdevice,0,0,0,0,0,1,1,0x00ff0062UL,0,0));
        assert(pal_op_records[0][0].calls==65535u);
        for (k=0;k<PAL_OP_MAX;++k) {v[2]=k;pal_op_record(2u,v);}
        assert(pal_op_used[2]==PAL_OP_MAX && pal_op_dropped[2]>0u);
        k=pal_op_dropped[2]; pal_op_trace=0; pal_op_record(2u,v);
        assert(pal_op_dropped[2]==k);
        puts("PASS: exact bounded optional DDI operation counts, zero/one geometry, errors, saturation and quiet switch");
    }
#endif
    /* Same native entry points, fixed sixteen colors and planar DDBs.
     * A packed buffer models logical screen storage; planar aperture
     * and register mock is exercised by test_win31_planar_screen. */
    {
        DWORD physical;
        rg_pixel pixel;
        PAL_LogicalPen lp;
        PAL_LogicalBrush lb;
        RG_Pen pen;
        RG_Brush brush;
        unsigned k;
        pal_cursor16_unbind(&pal_win16_cursor);
        assert(rg_init(&host.device,pixels,32,24,16,384UL,RG_FMT_INDEX4));
        assert(pal_fixed16_model(&host.colors,pal_vga_reference_table()));
        memset(pixels,0,sizeof(pixels));
        memset(mode,0,sizeof(mode)); mode[0]=13; mode[1]=1;
        mode[2]=2; mode[4]=9;
        assert(ColorInfo(&host.pdevice,0x000000ffUL,&physical)==0x000000ffUL &&
               physical==9u);
        assert(ColorInfo(&host.pdevice,9,0)==0x000000ffUL);
        assert(Pixel(&host.pdevice,3,0,9u,mode)==1u);
        assert(Pixel(&host.pdevice,3,0,0,0)==9u);
        assert(Pixel(&host.pdevice,3,0,16u,mode)==0x80000000UL);
        assert(ScanLR(&host.pdevice,0,0,9,1)==3u);
        memset(&dest_header,0,sizeof(dest_header));
        dest_header.bmWidth=8; dest_header.bmHeight=2;
        dest_header.bmWidthBytes=2; dest_header.bmWidthPlanes=4;
        dest_header.bmPlanes=4; dest_header.bmBitsPixel=1;
        dest_header.bmBits=0x0040000cUL;
        memset(bitmap_dest,0,sizeof(bitmap_dest));
        for(k=0;k<16;++k) {
            assert(Pixel(&dest_header,k%8,k/8,k,mode)==1u);
            assert(Pixel(&dest_header,k%8,k/8,0,0)==k);
        }
        assert(bitmap_dest[12]==0x55u && bitmap_dest[14]==0x33u &&
               bitmap_dest[16]==0x0fu && bitmap_dest[18]==0u);
        assert(BitBlt(&host.pdevice,0,0,&dest_header,0,0,8,2,0xcc0020UL,0,0));
        for(k=0;k<16;++k) assert(Pixel(&host.pdevice,k%8,k/8,0,0)==k);
        assert(BitBlt(&dest_header,0,0,&host.pdevice,0,0,8,2,0x330008UL,0,0));
        for(k=0;k<16;++k) assert(Pixel(&dest_header,k%8,k/8,0,0)==15u-k);
        make_dib(8,2,4);
        for(k=0;k<16;++k) {
            assert(pal_fixed16_from_pixel(&host.colors,k,&pixel));
            dib_quad(k,pixel);
        }
        memset(dib_data,0,8); dib_data[0]=0x12; dib_data[4]=0x9f;
        assert(DeviceBitmapBits(&dest_header,0,0,2,dib_data,dib_header,0,0)==2u);
        assert(Pixel(&dest_header,0,0,0,0)==9u &&
               Pixel(&dest_header,1,0,0,0)==15u);
        memset(dib_out,0xa5,8);
        assert(DeviceBitmapBits(&dest_header,1,0,2,dib_out,dib_header,0,0)==2u);
        assert(!memcmp(dib_data,dib_out,8));
        assert(pal_dib_dword(dib_header+32)==16UL);
        /* Nonidentity RGBQUAD table: red and blue must survive the
         * actual DDI upload followed by a screen copy (icon path). */
        make_dib(8,2,4);
        dib_word(32,4);
        dib_quad(0,0xffffffUL); dib_quad(1,0x0000ffUL);
        dib_quad(2,0xff0000UL); dib_quad(3,0x00ff00UL);
        memset(dib_data,0x12,8);
        assert(DeviceBitmapBits(&dest_header,0,0,2,dib_data,dib_header,0,0)==2u);
        assert(BitBlt(&host.pdevice,0,0,&dest_header,0,0,8,2,0xcc0020UL,0,0));
        assert(Pixel(&host.pdevice,0,0,0,0)==9u &&
               Pixel(&host.pdevice,1,0,0,0)==12u);
        dib_data[7]=0x42;
        assert(DeviceBitmapBits(&dest_header,0,0,2,dib_data,dib_header,0,0)==0u);
        assert(Pixel(&dest_header,7,0,0,0)==12u);
        make_dib(8,2,8);
        memset(dib_out,0xa5,16);
        assert(DeviceBitmapBits(&dest_header,1,0,2,dib_out,dib_header,0,0)==2u);
        assert(pal_dib_dword(dib_header+32)==16UL);
        assert(dib_out[0]==9u && dib_out[1]==12u);
        assert(pal_dib_rgb(dib_header+40+9*4)==0xffUL);
        assert(pal_dib_rgb(dib_header+40+12*4)==0xff0000UL);
        make_dib(8,2,1);
        dib_quad(0,0xffffffUL); dib_quad(1,0);
        memset(dib_data,0,8); dib_data[4]=0x80;
        assert(DeviceBitmapBits(&dest_header,0,0,2,dib_data,dib_header,0,0)==2u);
        assert(Pixel(&dest_header,0,0,0,0)==0u &&
               Pixel(&dest_header,1,0,0,0)==15u);
        assert(DeviceBitmapBits(&dest_header,1,0,2,dib_out,dib_header,0,0)==2u);
        assert(dib_out[4]==0x7fu && dib_out[0]==0xffu &&
               pal_dib_dword(dib_header+32)==2UL);
        assert(pal_dib_rgb(dib_header+40)==0 &&
               pal_dib_rgb(dib_header+44)==0xffffffUL);
        make_dib(8,2,8);
        dib_quad(177,0x00ff00UL); dib_quad(255,0xff0000UL);
        memset(dib_data,177,16); dib_data[15]=255;
        assert(DeviceBitmapBits(&dest_header,0,0,2,dib_data,dib_header,0,0)==2u);
        assert(Pixel(&dest_header,0,0,0,0)==10u &&
               Pixel(&dest_header,7,0,0,0)==12u);
        /* The same fixed-color table logic also handles mono DDBs. */
        dest_header.bmPlanes=1; dest_header.bmWidthPlanes=4;
        make_dib(8,2,4); dib_quad(1,0xffffffUL);
        dib_quad(2,0x000080UL); memset(dib_data,0x12,8);
        assert(DeviceBitmapBits(&dest_header,0,0,2,dib_data,dib_header,0,0)==2u);
        assert(Pixel(&dest_header,0,0,0,0)==1u &&
               Pixel(&dest_header,1,0,0,0)==0u);
        make_dib(8,2,4);
        assert(DeviceBitmapBits(&dest_header,1,0,2,dib_out,dib_header,0,0)==2u);
        assert(dib_out[0]==0x10u && pal_dib_dword(dib_header+32)==2UL);
        assert(pal_dib_rgb(dib_header+44)==0xffffffUL);
        dest_header.bmPlanes=4;
        puts("PASS: fixed-color RGBQUAD DIB resource upload, 4/8/1bpp export, mono DDB and truncated table rejection");
        assert(ExtTextOut(&host.pdevice,0,0,clip,(LPSTR)str,2,font_area,
                          mode,0,0,0,0)==0x00080010UL);
        assert(rg_get_pixel(&host.device,3,0,&pixel) && pixel==9u);
        memset(&lp,0,sizeof(lp)); lp.style=RG_PEN_SOLID;
        lp.color=0x0000ff00UL; lp.width.x=1;
        memset(&lb,0,sizeof(lb)); lb.style=RG_BRUSH_SOLID; lb.color=0x000000ffUL;
        assert(RealizeObject(&host.pdevice,1,&lp,&pen,0)==sizeof(pen));
        assert(RealizeObject(&host.pdevice,2,&lb,&brush,0)==sizeof(brush));
        assert(pen.color==10u && brush.foreground==9u);
        pts[0].x=1; pts[0].y=12; pts[1].x=10; pts[1].y=20;
        assert(Output(&host.pdevice,6,2,pts,&pen,&brush,mode,clip)==1u);
        assert(Pixel(&host.pdevice,1,12,0,0)==10u);
        assert(Pixel(&host.pdevice,5,15,0,0)==9u);
        pal_cursor16_bind(&pal_win16_cursor,&host.device);
        MoveCursor(1,12); CheckCursor();
        memset(cursor_shape,0,sizeof(cursor_shape));
        cursor_shape[4]=8;cursor_shape[6]=8;cursor_shape[8]=4;
        cursor_shape[10]=1;cursor_shape[11]=1;
        for(k=0;k<32u;++k) cursor_shape[12+k]=0xff;
        cursor_shape[12]=0x7f;
        SetCursor(cursor_shape);
        assert(rg_get_pixel(&host.device,1,12,&pixel) && pixel==0u);
        SetCursor(0);
        assert(rg_get_pixel(&host.device,1,12,&pixel) && pixel==10u);
        pal_cursor16_unbind(&pal_win16_cursor);
        for(k=0;k<256;++k) palette_table[k]=0xffffu;
        GetPalTrans(palette_table);
        for(k=0;k<256;++k) assert(palette_table[k]==0xffffu);
        /* A 150 KiB color DDB crosses two selectors, preserving padding.
         * This is the native adapter route GDI can now request. */
        dest_header.bmWidth=640; dest_header.bmHeight=480;
        dest_header.bmWidthBytes=80; dest_header.bmWidthPlanes=38400UL;
        dest_header.bmBits=0x00700000UL;
        dest_header.bmSegmentIndex=8; dest_header.bmScanSegment=204;
        dest_header.bmFillBytes=256;
        memset(raw_segments,0,sizeof(raw_segments));
        assert(Pixel(&dest_header,639,203,13u,mode)==1u);
        assert(Pixel(&dest_header,0,204,10u,mode)==1u);
        assert(Pixel(&dest_header,639,407,7u,mode)==1u);
        assert(Pixel(&dest_header,0,408,5u,mode)==1u);
        assert(Pixel(&dest_header,639,479,15u,mode)==1u);
        assert(Pixel(&dest_header,639,203,0,0)==13u &&
               Pixel(&dest_header,0,204,0,0)==10u &&
               Pixel(&dest_header,639,407,0,0)==7u &&
               Pixel(&dest_header,0,408,0,0)==5u &&
               Pixel(&dest_header,639,479,0,0)==15u);
        assert(raw_segments[0][65279]==1u && raw_segments[1][80]==128u &&
               raw_segments[2][0]==128u);
        assert(BitBlt(&host.pdevice,0,0,&dest_header,0,408,8,2,0xcc0020UL,0,0));
        assert(Pixel(&host.pdevice,0,0,0,0)==5u);
        for(k=65280u;k<65536u;++k) assert(!raw_segments[0][k] && !raw_segments[1][k]);
        puts("PASS: actual Win16 150 KiB planar DDB across selectors and screen BitBlt");
        puts("PASS: actual Win16 INDEX4 ColorInfo, Pixel, ScanLR, planar DDB, ROP3, DIB, text, Output and cursor");
    }
    /* No destination/session: fail closed, never touch memory. */
    pal_active_host=0;
    ext=ExtTextOut((LPVOID)&host.pdevice,0,0,clip,(LPSTR)str,2,
         (LPVOID)font_area,(LPVOID)mode,0,0,opaque,0);
    assert(ext==0x80000000UL);
    puts("PASS: actual Win16 text wrappers plus required DDK bootstrap exports, font widths, cursor, memory bitmap transfers and outline inversion");
    return 0;
}
