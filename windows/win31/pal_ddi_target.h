#ifndef PAL_DDI_TARGET_H
#define PAL_DDI_TARGET_H
#include "pal_bitmap_device.h"
#include "pal_ddi_objects.h"
#include "rg_gdi_output.h"

/* Host-staged, synchronous adapter. Caller copies/validates access to
 * near header images; token is the original DDI operand identity.
 * NULL bitmap denotes the installed screen, never a memory operand.
 * One selector address space per call; callbacks must be checked and
 * stable for the call. No native pointer dereference or VDD ownership. */
typedef RG_Device *(*PAL_DDIScreenFn)(void *,PAL_U32);
/* A validated host supplies the screen lookup and color policy. This
 * adapter does not own or activate hardware; lookup validates liveness. */
typedef struct PAL_DDISession {
    void *screen_context;
    PAL_DDIScreenFn screen;
    PAL_U32 token;
    PAL_ObjectPolicy policy;
} PAL_DDISession;
typedef struct PAL_DDITarget {
    PAL_U32 token;
    const PAL_BITMAP16 *bitmap;
} PAL_DDITarget;
typedef struct PAL_DDIMemory {
    void *cookie;
    PAL_DDBRead read;
    PAL_DDBWrite write;
} PAL_DDIMemory;
typedef struct PAL_DDIMaskColors {
    PAL_U32 text, background; /* physical display pixels when mixed */
} PAL_DDIMaskColors;

int pal_ddi_target_pixel(PAL_DDISession *,const PAL_DDIMemory *,
    const PAL_DDITarget *,int,int,PAL_U32,unsigned,PAL_U32 *);
int pal_ddi_target_scanlr(PAL_DDISession *,const PAL_DDIMemory *,
    const PAL_DDITarget *,int,int,PAL_U32,unsigned,int *);
/* Shared raw/mono/solid ROP3; unused operands ignored. A pattern is
 * already destination-format physical color, not a realized brush.
 * Mixed masks require explicit colors (0 selects text, 1 background;
 * reduction compares source with background). Caller owns serialization,
 * cursor exclusion, and must not supply hidden selector aliases. */
int pal_ddi_target_blit(PAL_DDISession *,const PAL_DDIMemory *,
    const PAL_DDITarget *,int,int,const PAL_DDITarget *,int,int,
    int,int,unsigned long,const PAL_U32 *,const PAL_DDIMaskColors *);
/* Copy an 8x8 DDB into an owned cached tile. The origin is the POINT
 * value from RealizeObject; no pointers embedded in the result. */
int pal_ddi_target_tile(PAL_DDISession *,const PAL_DDIMemory *,
    const PAL_DDITarget *,unsigned,unsigned,RG_Brush *);
/* Cached brush version of BitBlt. Solid/bitmap-pattern brushes only;
 * reject hatch and hollow for pattern-dependent ROPs. Used mode
 * colors are physical, not COLORREFs. */
int pal_ddi_target_object_blit(PAL_DDISession *,const PAL_DDIMemory *,
    const PAL_DDITarget *,int,int,const PAL_DDITarget *,int,int,
    int,int,unsigned long,const RG_Brush *,const PAL_DDIDrawMode *);
/* DDI-style near POINT array and optional near clip. 4=scanline list,
 * 6=rectangle, 18=polyline. Caller validates native ranges and owns
 * cursor exclusion. No BEGIN/END cursor policy at this stage. */
int pal_ddi_target_output(PAL_DDISession *,const PAL_DDIMemory *,
    const PAL_DDITarget *,unsigned,unsigned,const PAL_POINT16 *,
    const PAL_Rect16 *,const RG_Pen *,const RG_Brush *,
    const PAL_DDIDrawMode *);
#endif
