#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "rg_cursor.h"
#define W 40u
#define H 32u
static rg_u8 framebuffer[W*H];
static rg_u8 video[256u*1024u];
static rg_u8 vr(void *ctx,rg_offset off){(void)ctx;return video[off];}
static void vw(void *ctx,rg_offset off,rg_u8 value)
{(void)ctx;video[off]=value;}
/* Independent raw-byte reference: never uses rg_get_pixel, rg_put_pixel
 * or the production mask/format table to calculate expected output. */
#define MW 40u
#define MH 36u
#define MCAP (2184UL*MH+7UL)
static rg_u8 matrix_ram[MCAP], matrix_original[MCAP], matrix_expected[MCAP];
static unsigned reads,writes,pixel_calls;
static rg_u8 matrix_read(void *ctx,rg_offset off)
{
    assert(off<MCAP); ++reads;
    return ((rg_u8 *)ctx)[off];
}
static void matrix_write(void *ctx,rg_offset off,rg_u8 v)
{
    assert(off<MCAP); ++writes; ((rg_u8 *)ctx)[off]=v;
}
static void count_pixel(RG_Device *d,int x,int y,rg_pixel v)
{
    ++pixel_calls; rg_software_pixel(d,x,y,v);
}
static unsigned ref_state(unsigned x,unsigned y,unsigned seed)
{
    return (x+3u*y+seed)%4u;
}
static void make_masks(rg_u8 *a,rg_u8 *b,unsigned w,unsigned h,unsigned seed)
{
    unsigned x,y,stride=(w+7u)/8u,state,bit;
    memset(a,0xff,RG_CURSOR_MASK_BYTES);
    memset(b,0,RG_CURSOR_MASK_BYTES);
    for(y=0;y<h;++y) for(x=0;x<w;++x) {
        state=ref_state(x,y,seed); bit=128u>>(x%8u);
        if (!(state&2u)) a[y*stride+x/8u]&=(rg_u8)~bit;
        if (state&1u) b[y*stride+x/8u]|=(rg_u8)bit;
    }
}
/* Apply one mask state directly to each of a physical pixel's bits.
 * Logical bits are MSB-first in packed formats, little-endian in wide
 * formats. Inverting all 32 bits includes the X/alpha storage byte. */
static unsigned reference_cursor(rg_offset stride,rg_offset cap,unsigned bits,
                                  unsigned w,unsigned h,int hx,int hy,
                                  int px,int py,unsigned seed)
{
    unsigned x,y,i,state,bit,old,newbit,changed=0,different;
    long sx,sy;
    rg_offset off;
    memcpy(matrix_expected,matrix_original,(size_t)cap);
    for(y=0;y<h;++y) for(x=0;x<w;++x) {
        sx=(long)px-hx+x; sy=(long)py-hy+y;
        if(sx<0 || sy<0 || sx>=MW || sy>=MH) continue;
        state=ref_state(x,y,seed); different=0;
        for(i=0;i<bits;++i) {
            if(bits<8) {
                off=(rg_offset)sy*stride+((rg_offset)sx*bits+i)/8u;
                bit=128u>>(((unsigned)sx*bits+i)%8u);
            } else {
                off=(rg_offset)sy*stride+(rg_offset)sx*(bits/8u)+i/8u;
                bit=1u<<(i%8u);
            }
            old=(matrix_original[off]&bit)!=0;
            newbit=(state&2u)?old:0u;
            if(state&1u) newbit^=1u;
            if(newbit!=old) different=1;
            if(newbit) matrix_expected[off]|=(rg_u8)bit;
            else matrix_expected[off]&=(rg_u8)~bit;
        }
        changed+=different;
    }
    return changed;
}
static void verify_visible(const RG_Cursor *c,rg_offset stride,rg_offset cap,
                           unsigned bits,unsigned w,unsigned h,int hx,int hy,
                           int px,int py,unsigned seed)
{
    unsigned x,y;
    long mx,my;
    assert(c->visible);
    (void)reference_cursor(stride,cap,bits,w,h,hx,hy,px,py,seed);
    assert(!memcmp(matrix_ram,matrix_expected,(size_t)cap));
    for(y=0;y<MH;++y) for(x=0;x<MW;++x) {
        mx=(long)x-px+hx; my=(long)y-py+hy;
        assert(rg_cursor_intersects(c,(int)x,(int)y,1,1)==
               (mx>=0 && my>=0 && mx<(long)w && my<(long)h &&
                ref_state((unsigned)mx,(unsigned)my,seed)!=2u));
    }
}
static void test_matrix(void)
{
    static const unsigned depths[]={1,2,4,8,16,16,16,24,32,32};
    static const int points[][2]={{8,30},{9,30},{0,0},{39,35},{-50,-50}};
    static RG_Cursor c;
    RG_Device d,bad;
    RG_VramOps io;
    rg_u8 a[RG_CURSOR_MASK_BYTES],b[RG_CURSOR_MASK_BYTES];
    unsigned f,backing,shape,p,w,h,bits,seed,changed,oldcalls;
    int hx,hy;
    rg_offset stride,cap,j;
    io.read_byte=matrix_read; io.write_byte=matrix_write;
    for(f=0;f<10;++f) for(backing=0;backing<2;++backing) {
        bits=depths[f];
        stride=backing?2184UL:(MW*bits+7u)/8u+5u;
        cap=stride*MH+7UL;
        assert(cap<=MCAP);
        for(j=0;j<cap;++j)
            matrix_original[j]=(rg_u8)(j*73UL+(j>>5)+17UL);
        memcpy(matrix_ram,matrix_original,(size_t)cap);
        if(backing)
            assert(rg_init_vram(&d,MW,MH,stride,cap,
                                (RG_PixelFormat)(f+1),io,matrix_ram));
        else
            assert(rg_init(&d,matrix_ram,MW,MH,stride,cap,(RG_PixelFormat)(f+1)));
        d.ops.pixel=count_pixel;
        rg_cursor_init(&c);
        for(shape=0;shape<2;++shape) {
            w=shape?32u:11u; h=shape?32u:5u;
            hx=shape?-2:3; hy=shape?4:2; seed=shape;
            make_masks(a,b,w,h,seed);
            assert(rg_cursor_shape(&c,a,b,w,h,hx,hy));
            for(p=0;p<sizeof(points)/sizeof(points[0]);++p) {
                pixel_calls=reads=writes=0;
                changed=reference_cursor(stride,cap,bits,w,h,hx,hy,
                                         points[p][0],points[p][1],seed);
                assert(rg_cursor_show(&c,&d,points[p][0],points[p][1]));
                verify_visible(&c,stride,cap,bits,w,h,hx,hy,
                               points[p][0],points[p][1],seed);
                assert(pixel_calls==changed);
                oldcalls=pixel_calls;
                assert(rg_cursor_shape(&c,a,b,w,h,hx,hy));
                assert(c.visible && pixel_calls==oldcalls);
                bad=d; bad.surface.pixel_ops=0;
                assert(!rg_cursor_show(&c,&bad,0,0));
                bad=d; bad.ops.pixel=0;
                assert(!rg_cursor_show(&c,&bad,0,0));
                assert(c.visible && c.device==&d && pixel_calls==oldcalls);
                assert(!memcmp(matrix_ram,matrix_expected,(size_t)cap));
                rg_cursor_hide(&c);
                assert(pixel_calls==2u*changed);
                assert(!c.visible && !c.device);
                assert(!memcmp(matrix_ram,matrix_original,(size_t)cap));
                assert(!rg_cursor_intersects(&c,0,0,MW,MH));
                if(p==4) assert(!reads && !writes);
            }
            /* Overlapping move, then replacement of the visible mask. */
            assert(rg_cursor_show(&c,&d,8,30));
            assert(rg_cursor_move(&c,9,30));
            verify_visible(&c,stride,cap,bits,w,h,hx,hy,9,30,seed);
            make_masks(a,b,w,h,seed+1u);
            assert(rg_cursor_shape(&c,a,b,w,h,hx,hy));
            assert(!c.visible);
            assert(!memcmp(matrix_ram,matrix_original,(size_t)cap));
            assert(rg_cursor_show(&c,&d,9,30));
            verify_visible(&c,stride,cap,bits,w,h,hx,hy,9,30,seed+1u);
            rg_cursor_hide(&c);
            assert(!memcmp(matrix_ram,matrix_original,(size_t)cap));
        }
        /* Entirely transparent masks must perform no framebuffer I/O. */
        memset(a,0xff,sizeof a); memset(b,0,sizeof b);
        assert(rg_cursor_shape(&c,a,b,32,32,0,0));
        reads=writes=pixel_calls=0;
        assert(rg_cursor_show(&c,&d,4,4));
        assert(!rg_cursor_intersects(&c,0,0,MW,MH));
        rg_cursor_hide(&c);
        assert(!reads && !writes && !pixel_calls);
        assert(!memcmp(matrix_ram,matrix_original,(size_t)cap));
    }
    puts("PASS: all ten cursor formats; 200 position cases, 40 moves and 40 shape replacements, independent byte oracle, flat/callback, clipping, padding, no-op I/O");
}
static unsigned row_reads,row_writes,masked_writes;
static void block_read(void *ctx,rg_offset off,rg_u8 *out,unsigned n)
{
    assert(off<MCAP && n<=MCAP-off && n<=40u);
    ++row_reads; memcpy(out,(rg_u8 *)ctx+off,n);
}
static void block_write(void *ctx,rg_offset off,const rg_u8 *in,unsigned n)
{
    assert(off<MCAP && n<=MCAP-off && n<=40u);
    ++row_writes; memcpy((rg_u8 *)ctx+off,in,n);
}
static void masked_write(void *ctx,rg_offset off,rg_u8 value,rg_u8 mask)
{
    rg_u8 *p=(rg_u8 *)ctx+off;
    assert(off<MCAP); ++masked_writes;
    *p=(rg_u8)((*p&~mask)|(value&mask));
}
static void test_block_cursor(void)
{
    static RG_Cursor c;
    RG_Device d;
    RG_VramOps io;
    rg_u8 a[128],b[128];
    static const int points[][2]={{5,7},{6,7},{0,0},{39,35},{-50,-50}};
    unsigned f,bits,p,seed,w,h;
    rg_offset stride,cap,j;
    int hx,hy;
    io.read_byte=matrix_read; io.write_byte=matrix_write;
    for(f=RG_FMT_INDEX1;f<=RG_FMT_INDEX8;++f) {
        bits=rg_pixel_bits((RG_PixelFormat)f);
        stride=2184UL; cap=stride*MH+7UL;
        for(j=0;j<cap;++j) matrix_original[j]=(rg_u8)(j*17UL+(j>>8)+0x55);
        memcpy(matrix_ram,matrix_original,cap);
        assert(rg_init_vram(&d,MW,MH,stride,cap,(RG_PixelFormat)f,io,matrix_ram));
        d.read_block=block_read; d.write_block=block_write; d.write_masked_byte=masked_write;
        rg_cursor_init(&c);
        for(seed=0;seed<2u;++seed) {
            w=seed?32u:11u; h=seed?32u:5u; hx=seed?-2:3; hy=seed?4:2;
            make_masks(a,b,w,h,seed);
            assert(rg_cursor_shape(&c,a,b,w,h,hx,hy));
            for(p=0;p<sizeof(points)/sizeof(points[0]);++p) {
                row_reads=row_writes=masked_writes=reads=writes=0;
                assert(rg_cursor_show(&c,&d,points[p][0],points[p][1]));
                verify_visible(&c,stride,cap,bits,w,h,hx,hy,points[p][0],points[p][1],seed);
                assert(row_reads<=h && !reads && !writes);
                if(p==4u) assert(!row_reads && !row_writes && !masked_writes);
                rg_cursor_hide(&c);
                assert(!memcmp(matrix_ram,matrix_original,cap));
            }
            assert(rg_cursor_show(&c,&d,5,7));
            assert(rg_cursor_move(&c,6,7));
            verify_visible(&c,stride,cap,bits,w,h,hx,hy,6,7,seed);
            rg_cursor_hide(&c); assert(!memcmp(matrix_ram,matrix_original,cap));
        }
        /* An unrelated update to a transparent pixel sharing a byte
         * must survive hide (saved-under never covers this pixel). */
        memset(a,0xff,sizeof(a)); memset(b,0,sizeof(b));
        a[0]=0x7f;
        assert(rg_cursor_shape(&c,a,b,2,1,0,0));
        assert(rg_cursor_show(&c,&d,0,0));
        assert(rg_put_pixel(&d,1,0,d.surface.pixel_ops->mask));
        rg_cursor_hide(&c);
        {
            rg_pixel px;
            assert(rg_get_pixel(&d,1,0,&px) && px==d.surface.pixel_ops->mask);
        }
        memcpy(matrix_ram,matrix_original,cap);
        memset(a,0xff,sizeof(a)); memset(b,0,sizeof(b));
        assert(rg_cursor_shape(&c,a,b,32,32,0,0));
        row_reads=row_writes=masked_writes=reads=writes=0;
        assert(rg_cursor_show(&c,&d,4,4)); rg_cursor_hide(&c);
        assert(!row_reads && !row_writes && !masked_writes && !reads && !writes);
    }
    puts("PASS: grouped cursor rows, 40 clipped cases, overlap moves, preserved transparent neighbors and no scalar I/O");
}
int main(void)
{
    static RG_Cursor c; /* avoid a 4K stack frame on Win16 */
    RG_Device d,banked;
    RG_VramOps io;
    rg_u8 andmask[8],xormask[8];
    unsigned i;
    rg_cursor_init(&c);
    assert(rg_init(&d,framebuffer,W,H,W,W*H,RG_FMT_INDEX8));
    memset(framebuffer,0x55,sizeof(framebuffer));
    memset(andmask,0xFF,sizeof(andmask));
    memset(xormask,0,sizeof(xormask));
    /* Four outcomes: black, white, unchanged, inverted. */
    andmask[0]=0x30; xormask[0]=0x50;
    assert(!rg_cursor_show(&c,&d,6,5));
    assert(!rg_cursor_shape(&c,andmask,xormask,0,8,0,0));
    assert(rg_cursor_shape(&c,andmask,xormask,8,8,0,0));
    assert(rg_cursor_show(&c,&d,6,5));
    assert(framebuffer[5*W+6]==0); /* AND=0 XOR=0 */
    assert(framebuffer[5*W+7]==255); /* AND=0 XOR=1 */
    assert(framebuffer[5*W+8]==0x55); /* AND=1 XOR=0 */
    assert(framebuffer[5*W+9]==0xAA); /* AND=1 XOR=1 */
    assert(rg_cursor_move(&c,9,5));
    assert(framebuffer[5*W+6]==0x55); /* restored after moving */
    assert(framebuffer[5*W+9]==0);
    rg_cursor_hide(&c);
    for (i=0;i<W*H;++i) assert(framebuffer[i]==0x55);
    assert(rg_cursor_shape(&c,andmask,xormask,8,8,2,3));
    assert(rg_cursor_show(&c,&d,0,0)); /* negative hot-spot origin clipped */
    rg_cursor_hide(&c);
    for (i=0;i<W*H;++i) assert(framebuffer[i]==0x55);
    assert(rg_cursor_shape(&c,andmask,xormask,8,8,-1,2));
    assert(rg_cursor_show(&c,&d,0,0));
    rg_cursor_hide(&c);
    for (i=0;i<W*H;++i) assert(framebuffer[i]==0x55);

    memset(video,0x55,sizeof(video));
    io.read_byte=vr; io.write_byte=vw;
    assert(rg_init_vram(&banked,640,400,640,256u*1024UL,
                        RG_FMT_INDEX8,io,0));
    assert(rg_cursor_shape(&c,andmask,xormask,8,8,0,0));
    assert(rg_cursor_show(&c,&banked,254,102));
    assert(video[102UL*640UL+254UL]==0);
    assert(video[102UL*640UL+255UL]==255);
    assert(video[102UL*640UL+256UL]==0x55);
    assert(video[102UL*640UL+257UL]==0xAA);
    rg_cursor_hide(&c);
    for (i=250;i<265u;++i)
        assert(video[102UL*640UL+(rg_offset)i]==0x55);
    puts("PASS: shared software cursor AND/XOR, save-under, move, clip, banked restore");
    test_matrix();
    test_block_cursor();
    return 0;
}
