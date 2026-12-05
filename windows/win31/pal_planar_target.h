#ifndef PAL_PLANAR_TARGET_H
#define PAL_PLANAR_TARGET_H
#include "pal_planar_screen.h"
#include "pal_planar_bitmap.h"

/* Host-staged, synchronous adapter. Caller copies/validates access to
 * near header images; token is the original DDI operand identity.
 * NULL bitmap denotes the installed screen, never a memory operand.
 * One selector address space per call; callbacks must be checked and
 * stable for the call. No native pointer dereference or VDD ownership. */
typedef struct PAL_PlanarTarget {
    PAL_U32 token;
    const PAL_BITMAP16 *bitmap;
} PAL_PlanarTarget;
typedef struct PAL_PlanarMemory {
    void *cookie;
    PAL_DDBRead read;
    PAL_DDBWrite write;
} PAL_PlanarMemory;
typedef struct PAL_PlanarMaskColors {
    PAL_U32 text, background; /* physical INDEX4 nibbles when mixed */
} PAL_PlanarMaskColors;

int pal_planar_target_pixel(PAL_PlanarScreen *,const PAL_PlanarMemory *,
    const PAL_PlanarTarget *,int,int,PAL_U32,unsigned,PAL_U32 *);
int pal_planar_target_scanlr(PAL_PlanarScreen *,const PAL_PlanarMemory *,
    const PAL_PlanarTarget *,int,int,PAL_U32,unsigned,int *);
/* Shared raw/mono/solid ROP3; unused operands ignored. A pattern is
 * already destination-format physical color, not a realized brush.
 * Mixed masks require explicit colors (0 selects text, 1 background;
 * reduction compares source with background). Caller owns serialization,
 * cursor exclusion, and must not supply hidden selector aliases. */
int pal_planar_target_blit(PAL_PlanarScreen *,const PAL_PlanarMemory *,
    const PAL_PlanarTarget *,int,int,const PAL_PlanarTarget *,int,int,
    int,int,unsigned long,const PAL_U32 *,const PAL_PlanarMaskColors *);
#endif
