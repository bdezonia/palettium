#ifndef RG_COLOR_BLIT_H
#define RG_COLOR_BLIT_H
#include "rg_color.h"
#include "rg_gdi_blit.h"
/* Explicit semantic transfer. The source and destination models must match
 * their devices; palettes are borrowed, stable during the whole operation.
 * Raw copies and GDI mono mask conversion use their existing entry points.
 * A non-null tile overrides solid. Both are destination physical values. */
int rg_color_blit(RG_Device *dst, RG_Device *src,
                  int dx,int dy,int sx,int sy,int width,int height,
                  unsigned long win_rop,rg_pixel solid,const RG_Brush *tile,
                  const RG_ColorModel *source,const RG_ColorModel *dest);
#endif
