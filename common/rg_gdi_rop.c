#include "rg_gdi_rop.h"

/* Four bitwise minterms evaluate all storage bits in parallel. */
static rg_pixel binary(unsigned truth, rg_pixel s, rg_pixel d)
{
    rg_pixel out=0;
    if (truth & 1u) out |= ~s & ~d;
    if (truth & 2u) out |= ~s & d;
    if (truth & 4u) out |= s & ~d;
    if (truth & 8u) out |= s & d;
    return out;
}

rg_pixel rg_gdi_rop3_pixel(unsigned rop3, rg_pixel pattern,
                           rg_pixel source, rg_pixel dest, rg_pixel mask)
{
    return ((~pattern & binary(rop3 & 15u,source,dest)) |
            (pattern & binary((rop3 >> 4) & 15u,source,dest))) & mask;
}

rg_pixel rg_gdi_rop2_pixel(unsigned rop2, rg_pixel pen,
                           rg_pixel dest, rg_pixel mask)
{
    if (rop2 < 1u || rop2 > 16u) return dest & mask;
    return binary(rop2-1u,pen,dest) & mask;
}

rg_u8 rg_gdi_rop3_byte(unsigned rop3, rg_u8 pattern,
                      rg_u8 source, rg_u8 dest)
{
    return (rg_u8)rg_gdi_rop3_pixel(rop3,pattern,source,dest,255UL);
}

unsigned rg_gdi_rop3_code(unsigned long win_rop)
{
    return (unsigned)((win_rop >> 16) & 255UL);
}

int rg_gdi_rop3_to_rop2(unsigned rop3)
{
    unsigned lo = rop3 & 15U;
    if (((rop3 >> 4) & 15U) != lo) return -1;
    return (int)lo;
}

rg_u8 rg_gdi_rop2_byte(unsigned rop2, rg_u8 pen, rg_u8 dest)
{
    return (rg_u8)rg_gdi_rop2_pixel(rop2,pen,dest,255UL);
}
