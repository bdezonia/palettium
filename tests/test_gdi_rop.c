#include "rg_gdi_rop.h"
#include "rg_cursor.h"
#include <stdio.h>
#include <assert.h>
#include <string.h>

static unsigned failures;
static void check(int condition, const char *name)
{
    if (!condition) { ++failures; printf("FAIL: %s\n", name); }
}

/* An independently expressed bitplane reference using minterms. */
static unsigned reference(unsigned r, unsigned p, unsigned s, unsigned d)
{
    unsigned result = 0;
    unsigned i;
    for (i = 0; i != 8U; ++i) {
        unsigned mask = ((i & 4U) ? p : (~p)) &
                        ((i & 2U) ? s : (~s)) &
                        ((i & 1U) ? d : (~d));
        if (r & (1U << i)) result |= mask;
    }
    return result & 255U;
}

/* Independent bit-by-bit oracle; fixed 32 iterations avoids host long width
 * and 16-bit unsigned-int assumptions. */
static rg_pixel wide_reference(unsigned code, rg_pixel p, rg_pixel s,
                               rg_pixel d, rg_pixel mask)
{
    unsigned b, idx;
    rg_pixel out=0, bit;
    for(b=0;b<32u;++b) {
        bit=1UL<<b;
        idx=(p&bit?4u:0u)+(s&bit?2u:0u)+(d&bit?1u:0u);
        if(code&(1u<<idx)) out|=bit;
    }
    return out&mask;
}
static void wide_tests(void)
{
    static const rg_pixel masks[]={1UL,3UL,15UL,255UL,65535UL,
                                  0xffffffUL,0xffffffffUL};
    static const rg_pixel samples[]={0UL,0xffffffffUL,0x80000000UL,
        0x12345678UL,0xfedcba98UL,0xaaaaaaaaUL,0x55555555UL,0x01010101UL};
    unsigned m,r,p,s,d;
    unsigned long n=0;
    for(m=0;m<sizeof(masks)/sizeof(masks[0]);++m)
        for(r=0;r<256u;++r) for(p=0;p<8u;++p)
            for(s=0;s<8u;++s) for(d=0;d<8u;++d) {
                check(rg_gdi_rop3_pixel(r,samples[p],samples[s],samples[d],masks[m])==
                    wide_reference(r,samples[p],samples[s],samples[d],masks[m]),"wide ROP3");
                if(r<16u) check(rg_gdi_rop2_pixel(r+1u,samples[s],samples[d],masks[m])==
                    wide_reference(r|(r<<4),0,samples[s],samples[d],masks[m]),"wide ROP2");
                ++n;
            }
    check(rg_gdi_rop2_pixel(0,0,0xffffffffUL,15UL)==15UL,"invalid ROP2 low");
    check(rg_gdi_rop2_pixel(17,0,0xffffffffUL,65535UL)==65535UL,"invalid ROP2 high");
    printf("PASS: %lu full-width ROP3 and %lu ROP2 comparisons, seven storage masks\n",n,n/16UL);
}
/* Independent storage oracle: MSB-first packed bits, little-endian
 * multi-byte pixels, fixed padding and untouched neighboring pixels. */
static void raw_store(rg_u8 *buf,unsigned bits,unsigned x,unsigned y,rg_pixel v)
{
    unsigned i,off=y*40u;
    if (bits<8u) {
        unsigned shift=8u-bits-(x*bits)%8u;
        unsigned mask=((1u<<bits)-1u)<<shift;
        off+=x*bits/8u;
        buf[off]=(rg_u8)((buf[off]&~mask)|((unsigned)v<<shift));
    } else {
        off+=x*(bits/8u);
        for (i=0;i<bits/8u;++i) buf[off+i]=(rg_u8)(v>>(8u*i));
    }
}
static unsigned reads,writes,overrides;
static rg_u8 point_read(void *p,rg_offset off)
{ ++reads; assert(off<80UL); return ((rg_u8 *)p)[off]; }
static void point_write(void *p,rg_offset off,rg_u8 value)
{ ++writes; assert(off<80UL); ((rg_u8 *)p)[off]=value; }
static void point_override(RG_Device *d,int x,int y,rg_pixel value)
{ ++overrides; rg_software_pixel(d,x,y,value); }
static void point_tests(void)
{
    static const unsigned depths[]={1,2,4,8,16,16,16,24,32,32};
    static const rg_pixel masks[]={1UL,3UL,15UL,255UL,65535UL,65535UL,
        65535UL,0xffffffUL,0xffffffffUL,0xffffffffUL};
    RG_Device dev;
    RG_VramOps io;
    rg_u8 actual[80],expected[80];
    rg_pixel mask,src,dst,out,value;
    unsigned f,b,r,i,style,access,n=0;
    int found;
    unsigned y,start,pattern,expected_reads,scan_cases=0;
    int at,step,want;
    io.read_byte=point_read; io.write_byte=point_write;
    for (f=0;f<10u;++f) for (access=0;access<2u;++access) {
        b=depths[f]; mask=masks[f];
        if (access) assert(rg_init_vram(&dev,9,2,40,80,(RG_PixelFormat)(f+1u),io,actual));
        else assert(rg_init(&dev,actual,9,2,40,80,(RG_PixelFormat)(f+1u)));
        dev.ops.pixel=point_override;
        for (r=1;r<=16u;++r) for (i=0;i<4u;++i) {
            src=(i&1u)?mask:(0x12345678UL&mask);
            dst=(i&2u)?mask:(0xabcdef01UL&mask);
            memset(actual,0x5a,sizeof(actual));
            raw_store(actual,b,5,1,dst);
            memcpy(expected,actual,sizeof(actual));
            value=wide_reference((r-1u)|((r-1u)<<4),0,src,dst,mask);
            raw_store(expected,b,5,1,value);
            reads=writes=overrides=0;
            assert(rg_gdi_pixel(&dev,5,1,src,r,&out) && out==1UL);
            assert(overrides==1u && !memcmp(actual,expected,sizeof(actual)));
            if (access && r==13u && b>=8u) assert(!reads && writes==b/8u);
            assert(rg_gdi_pixel(&dev,5,1,0xffffffffUL,0,&out) && out==value);
            ++n;
        }
        memset(actual,0x5a,sizeof(actual));
        for(i=0;i<9u;++i) raw_store(actual,b,i,0,i==4u?mask:0UL);
        for(style=0;style<4u;++style) {
            assert(rg_gdi_scanlr(&dev,4,0,mask,style,&found));
            assert(found==((style&1u)?4:((style&2u)?3:5)));
            assert(rg_gdi_scanlr(&dev,(style&2u)?8:0,0,mask,style,&found));
            assert(found==((style&1u)?4:((style&2u)?8:0)));
        }
        assert(rg_gdi_scanlr(&dev,5,0,mask,1,&found) && found==-1);
        assert(rg_gdi_scanlr(&dev,3,0,mask,3,&found) && found==-1);
        /* Independent scan oracle, every start and style, both rows,
         * padded stride, ten formats and both storage routes. */
        for(pattern=0;pattern<32u;++pattern) {
            memset(actual,0xa5,sizeof(actual));
            for(y=0;y<2u;++y) for(i=0;i<9u;++i)
                raw_store(actual,b,i,y,((pattern >> ((i+y)%5u))&1u)?mask:0UL);
            memcpy(expected,actual,sizeof(actual));
            for(y=0;y<2u;++y) for(start=0;start<9u;++start)
                for(style=0;style<4u;++style) {
                    want=-1; expected_reads=0; step=(style&2u)?-1:1;
                    for(at=(int)start;at>=0 && at<9;at+=step) {
                        ++expected_reads;
                        if (((pattern >> (((unsigned)at+y)%5u))&1u)==(style&1u)) {
                            want=at; break;
                        }
                    }
                    reads=writes=overrides=0;
                    assert(rg_gdi_scanlr(&dev,(int)start,(int)y,mask,style,&found));
                    assert(found==want && !writes && !overrides);
                    if(access) assert(reads==expected_reads*(b<8u?1u:b/8u));
                    assert(!memcmp(actual,expected,sizeof(actual)));
                    ++scan_cases;
                }
        }
        memcpy(expected,actual,sizeof(actual)); out=123UL; found=123;
        reads=writes=overrides=0;
        assert(!rg_gdi_pixel(&dev,-1,0,0,13,&out));
        assert(!rg_gdi_pixel(&dev,9,0,0,13,&out));
        assert(!rg_gdi_pixel(&dev,0,2,0,0,&out));
        assert(!rg_gdi_pixel(&dev,0,0,0,17,&out));
        if (mask<0xffffffffUL) {
            assert(!rg_gdi_pixel(&dev,0,0,mask+1UL,13,&out));
            assert(!rg_gdi_scanlr(&dev,0,0,mask+1UL,1,&found));
        }
        assert(!rg_gdi_scanlr(&dev,0,-1,0,1,&found));
        assert(!rg_gdi_scanlr(&dev,0,0,0,4,&found));
        assert(!rg_gdi_pixel(&dev,0,0,0,13,0));
        assert(!rg_gdi_scanlr(&dev,0,0,0,1,0));
        assert(out==123UL && found==123 && !reads && !writes && !overrides);
        assert(!memcmp(actual,expected,sizeof(actual)));
    }
    printf("PASS: %u independent scan cases, exact callback counts and no writes\n",scan_cases);
    printf("PASS: %u shared Pixel ROP2 cases, ten formats, flat/callback storage, ScanLR, dispatch and guards\n",n);
}
/* Independent oracle uses the pre-cursor raster and the input masks,
 * never the compositor's saved buffer or its mask-decoding helpers. */
static void cursor_scan_tests(void)
{
    static const unsigned depths[]={1,2,4,8,16,16,16,24,32,32};
    static const rg_pixel masks[]={1UL,3UL,15UL,255UL,65535UL,65535UL,
        65535UL,0xffffffUL,0xffffffffUL,0xffffffffUL};
    static const int positions[]={-32768,-10,-3,0,3,8,10,32767};
    static const int rows[]={-32768,-2,-1,0,1,2,32767};
    static const rg_u8 and_bits[]={0x99,0x66}, xor_bits[]={0x55,0xaa};
    RG_Device dev,other;
    RG_Cursor cursor;
    RG_VramOps io;
    rg_u8 actual[80], original[80], shown[80], other_pixels[80];
    rg_pixel mask,color;
    unsigned f,access,b,px,py,y,x,style,pattern,covered,expect_reads;
    unsigned long n=0;
    int want,found,at,step,cx,cy;
    long left,top;
    io.read_byte=point_read; io.write_byte=point_write;
    for(f=0;f<10u;++f) for(access=0;access<2u;++access) {
        b=depths[f];mask=masks[f];
        if(access) assert(rg_init_vram(&dev,9,2,40,80,(RG_PixelFormat)(f+1u),io,actual));
        else assert(rg_init(&dev,actual,9,2,40,80,(RG_PixelFormat)(f+1u)));
        assert(rg_init(&other,other_pixels,9,2,40,80,(RG_PixelFormat)(f+1u)));
        dev.ops.pixel=point_override;
        rg_cursor_init(&cursor);
        assert(rg_cursor_shape(&cursor,and_bits,xor_bits,8,2,1,0));
        for(pattern=0;pattern<4u;++pattern) {
            memset(actual,0xa5,sizeof(actual));
            for(y=0;y<2u;++y) for(x=0;x<9u;++x)
                raw_store(actual,b,x,y,((pattern>>( (x+y)&1u))&1u)?mask:0UL);
            memcpy(original,actual,sizeof(actual));
            memcpy(other_pixels,original,sizeof(original));
            for(px=0;px<sizeof(positions)/sizeof(positions[0]);++px)
            for(py=0;py<sizeof(rows)/sizeof(rows[0]);++py) {
                assert(rg_cursor_show(&cursor,&dev,positions[px],rows[py]));
                memcpy(shown,actual,sizeof(actual));
                left=(long)positions[px]-1L;top=rows[py];
                for(y=0;y<2u;++y) for(x=0;x<9u;++x)
                for(style=0;style<4u;++style) {
                    color=mask;want=-1;expect_reads=0;
                    step=(style&2u)?-1:1;
                    for(at=(int)x;at>=0 && at<9;at+=step) {
                        covered=0;
                        if ((long)at>=left && (long)at<left+8L &&
                            (long)y>=top && (long)y<top+2L) {
                            cx=(int)((long)at-left);cy=(int)((long)y-top);
                            covered=(((and_bits[cy] & ~xor_bits[cy]) >> (7-cx))&1u)==0;
                        }
                        if(!covered) ++expect_reads;
                        if(((pattern>>(((unsigned)at+y)&1u))&1u)==(style&1u)) {
                            want=at;break;
                        }
                    }
                    reads=writes=overrides=0;
                    assert(rg_gdi_scanlr_cursor(&dev,(int)x,(int)y,color,style,&cursor,&found));
                    assert(found==want && !writes && !overrides && cursor.visible);
                    if(access) assert(reads==expect_reads*(b<8u?1u:b/8u));
                    assert(!memcmp(actual,shown,sizeof(actual)));
                    assert(rg_gdi_scanlr_cursor(&other,(int)x,(int)y,color,style,&cursor,&found));
                    assert(found==want); /* foreign cursor ignored */
                    ++n;
                }
                found=123;reads=writes=overrides=0;
                assert(!rg_gdi_scanlr_cursor(&dev,0,0,mask,4,&cursor,&found));
                assert(!rg_gdi_scanlr_cursor(&dev,-1,0,mask,1,&cursor,&found));
                assert(found==123 && !reads && !writes && !overrides);
                rg_cursor_hide(&cursor);
                assert(!memcmp(actual,original,sizeof(actual)));
                assert(rg_gdi_scanlr_cursor(&dev,0,0,mask,1,&cursor,&found));
                assert(found==((pattern&1u)?0:((pattern&2u)?1:-1)));
            }
        }
    }
    printf("PASS: %lu cursor read-through searches, ten formats, both storage routes, exact reads and no writes\n",n);
}
int main(void)
{
    unsigned r, p, s, d;
    unsigned cases = 0;
    check(rg_gdi_rop3_code(0x00CC0020UL) == 0xCC, "SRCCOPY code");
    check(rg_gdi_rop3_code(0x00F00021UL) == 0xF0, "PATCOPY code");
    check(rg_gdi_rop3_code(0x005A0049UL) == 0x5A, "PATINVERT code");
    check(rg_gdi_rop3_byte(0xCC, 0xF0, 0x69, 0x12) == 0x69, "SRCCOPY");
    check(rg_gdi_rop3_byte(0xAA, 0xF0, 0x69, 0x12) == 0x12, "DSTCOPY");
    check(rg_gdi_rop3_byte(0xF0, 0xF0, 0x69, 0x12) == 0xF0, "PATCOPY");
    check(rg_gdi_rop3_byte(0x66, 0, 0x69, 0x12) == (0x69 ^ 0x12), "SRCINVERT");
    for (r = 0; r != 256U; ++r) {
        for (p = 0; p < 256U; p += 17U) {
            for (s = 0; s < 256U; s += 17U) {
                for (d = 0; d < 256U; d += 17U) {
                    ++cases;
                    if (rg_gdi_rop3_byte(r, (rg_u8)p, (rg_u8)s, (rg_u8)d) !=
                        reference(r, p, s, d)) {
                        check(0, "truth table");
                        return 1;
                    }
                }
            }
        }
        if ((r & 15U) == ((r >> 4) & 15U))
            check(rg_gdi_rop3_to_rop2(r) == (int)(r & 15U), "2-input reduction");
        else
            check(rg_gdi_rop3_to_rop2(r) == -1, "pattern-dependent detection");
    }
    wide_tests();
    point_tests();
    cursor_scan_tests();
    if (failures) return 1;
    printf("PASS: GDI ROP3: %u exhaustive ROP/byte-sample comparisons, 16 pattern-independent reductions\n", cases);
    return 0;
}
