#ifndef RG_GDI_ROP_H
#define RG_GDI_ROP_H

#include "rgfx.h"

/* Shared GDI interoperability, C89/Win16 friendly. No Windows headers.
 * Truth-table index is (pattern_bit << 2) | (source_bit << 1) | dest_bit.
 * Thus 0xCC=SRCCOPY, 0xAA=DSTCOPY, 0xF0=PATCOPY.
 */
/* Full-width raw storage operations. Mask is the destination storage mask;
 * RGB555 padding and XRGB high byte participate just as in raw rgfx.
 * The mask also bounds results on hosts where unsigned long exceeds 32 bits.
 * Invalid ROP2 returns masked destination. ROP3 uses the low eight bits. */
rg_pixel rg_gdi_rop3_pixel(unsigned rop3, rg_pixel pattern,
                           rg_pixel source, rg_pixel dest, rg_pixel mask);
rg_pixel rg_gdi_rop2_pixel(unsigned rop2, rg_pixel pen,
                           rg_pixel dest, rg_pixel mask);

/* Compatibility byte wrappers. */
rg_u8 rg_gdi_rop3_byte(unsigned rop3, rg_u8 pattern,
                      rg_u8 source, rg_u8 dest);

/* GDI ROP2 range 1..16: 13 is R2_COPYPEN. Both inputs are
 * physical 8-bit colors. */
rg_u8 rg_gdi_rop2_byte(unsigned rop2, rg_u8 pen, rg_u8 dest);

/* Extract ROP3 from a Windows DWORD raster-op code (e.g. 0x00CC0020UL).
 * Does NOT validate the non-truth-table bits of a GDI command.
 */
unsigned rg_gdi_rop3_code(unsigned long win_rop);

/* Return 4-bit source/destination truth table if the given ROP3 ignores
 * pattern (0..15). Return -1 if the result depends on pattern.
 */
int rg_gdi_rop3_to_rop2(unsigned rop3);

/* Optional bit-plane row ROP accelerator. Caller validates geometry,
 * operands and brush, clips both rectangles, and excludes the cursor.
 * Returns 0 without writes if storage cannot perform this operation. */
struct RG_Brush;
int rg_gdi_plane_blit(RG_Device *,RG_Device *,unsigned,unsigned,
                      unsigned,unsigned,unsigned,unsigned,unsigned,
                      const struct RG_Brush *,rg_pixel,rg_pixel,rg_pixel);

/* Physical single-pixel read (rop2=0) or write (1..16). A successful
 * write returns 1 in result; a read returns the raw pixel. On failure
 * result is unchanged. Colors must fit the storage mask except on reads.
 * Scan includes the starting pixel; style bit 0 selects equality, bit 1
 * selects leftward direction. A completed miss sets found=-1. */
int rg_gdi_pixel(RG_Device *dev, int x, int y, rg_pixel color,
                 unsigned rop2, rg_pixel *result);
int rg_gdi_scanlr(RG_Device *dev, int x, int y, rg_pixel color,
                  unsigned style, int *found);

/* Read-only screen scan through a software cursor. For a visible cursor
 * on this device use its saved-under values at nontransparent mask pixels;
 * everywhere else read the real surface. The caller MUST serialize cursor
 * movement/composition and framebuffer access for the complete search.
 * No cursor state changes or framebuffer writes. NULL uses ordinary scan. */
struct RG_Cursor;
int rg_gdi_scanlr_cursor(RG_Device *dev, int x, int y, rg_pixel color,
                         unsigned style, const struct RG_Cursor *cursor,
                         int *found);

#endif
