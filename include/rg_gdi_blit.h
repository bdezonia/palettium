#ifndef RG_GDI_BLIT_H
#define RG_GDI_BLIT_H
/* Portable GDI raster bridge: binary fast paths and solid-pattern ROP3.
 * Return 1 for performed, 0 for unsupported/invalid (no writes).
 * This is NOT a Windows DDI pointer decoder.
 */
#include "rgfx.h"
#include "rg_objects.h"
int rg_gdi_blit_rop3(RG_Device *dst, RG_Device *src,
                     int dx, int dy, int sx, int sy,
                     int width, int height, unsigned long win_rop);
/* DDK mono/color conversion for GDI memory BITMAPs: a mono 1 bit is
 * background (white), a 0 bit is text/foreground (black). Color->mono
 * writes 1 only for source pixels matching background. Only pattern-
 * independent ROP3 are currently accepted; refusal performs no writes.
 * Works between INDEX1 and any other format. For mono expansion both
 * colors must be destination pixels; for reduction background is a source
 * pixel and text is unused (legacy INDEX8 byte checks retained).
 * Same-format transfers of all raw formats keep the hardware blit override. */
int rg_gdi_blit_color(RG_Device *dst, RG_Device *src,
                      int dx, int dy, int sx, int sy,
                      int width, int height, unsigned long win_rop,
                      rg_pixel text_color, rg_pixel background_color);
/* All source-independent ROP3 with a solid pattern, including
 * PATINVERT/DSTINVERT. All raw formats, no source object required. */
int rg_gdi_blit_solid(RG_Device *dst, int dx, int dy, int width, int height,
                       unsigned long win_rop, rg_pixel pattern);
/* All 256 ROP3 truth tables for matching raw formats with a solid brush.
 * Cross-format mono-mask conversion works between INDEX1 and any format.
 * Pattern is a destination-format value. Source-independent operations
 * ignore src. Identical backing stores must be passed as one device. */
int rg_gdi_blit_pattern(RG_Device *dst, RG_Device *src,
                        int dx,int dy,int sx,int sy,int width,int height,
                        unsigned long win_rop,rg_pixel pattern,
                        rg_pixel text_color,rg_pixel background_color);
/* Resolved BitBlt dispatch: optional destination-format tile for a
 * pattern-dependent truth table, otherwise a solid pattern. Callers
 * resolve operands/colors/brushes and normalize aliases before entry;
 * supply zero as solid when no pattern is required. Both binary and
 * uniform-fill fast paths remain available. */
int rg_gdi_blit_resolved(RG_Device *dst, RG_Device *src,
                         int dx,int dy,int sx,int sy,int width,int height,
                         unsigned long win_rop,rg_pixel pattern,
                         const RG_Brush *tile,rg_pixel text_color,
                         rg_pixel background_color);
/* Tiled ROP3. Valid tile must already be converted to the destination
 * format, with matching storage depth. Same-format all ten formats;
 * INDEX1 to/from any format for mono-mask transfers. Source-independent operations
 * ignore src. Identical backing stores must be passed as one device. */
int rg_gdi_blit_tile(RG_Device *dst, RG_Device *src,
                     int dx,int dy,int sx,int sy,int width,int height,
                     unsigned long win_rop,const RG_Brush *brush,
                     rg_pixel text_color,rg_pixel background_color);
/* Explicit source translation, independent of the storage formats. Solid
 * pattern or optional destination-format tile. Source-independent ROPs ignore
 * translator/source. Callback must be deterministic, side-effect-free, and
 * stable for both preflight and drawing; invalid translations are rejected
 * before writes. Devices sharing storage must be represented by one device.
 * The caller owns cursor exclusion and stable source/palette state. */
typedef int (*RG_SourceTranslateFn)(const void *,rg_pixel,rg_pixel *);
int rg_gdi_blit_translated(RG_Device *,RG_Device *,int,int,int,int,int,int,
                     unsigned long,rg_pixel,const RG_Brush *,
                     RG_SourceTranslateFn,const void *);
/* Map a physical source pixel into a monochrome output bit.
 * The DDK's white/background bit is 1. */
unsigned rg_gdi_mono_color(rg_pixel physical, rg_pixel background_color);
#endif
