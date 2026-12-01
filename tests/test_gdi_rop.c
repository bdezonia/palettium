#include "rg_gdi_rop.h"
#include <stdio.h>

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
    if (failures) return 1;
    printf("PASS: GDI ROP3: %u exhaustive ROP/byte-sample comparisons, 16 pattern-independent reductions\n", cases);
    return 0;
}
