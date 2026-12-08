#ifndef PAL_SCREEN_BACKING_H
#define PAL_SCREEN_BACKING_H
#include "rgfx.h"

/* One packed software surface, with authoritative resident RAM.
 * Physical output is write-through only while the owner permits it.
 * No allocation, pointer crossing a 64 KiB selector, or renderer change
 * during a hardware ownership transition. */
#define PAL_BACKING_SHIFT 15u
#define PAL_BACKING_CHUNK 32768u
#define PAL_BACKING_MAX 32u
typedef struct PAL_BackingBlock {
    rg_u8 *bytes;
    unsigned handle;
} PAL_BackingBlock;
typedef int (*PAL_BackingAlloc)(PAL_BackingBlock *,unsigned);
typedef void (*PAL_BackingFree)(PAL_BackingBlock *);
typedef struct PAL_ScreenBacking {
    RG_Device *device;
    RG_Device mirror; /* same bytes, RAM-only writes for engine mirroring */
    RG_VramOps physical;
    void *physical_context;
    RG_ReadBlockFn physical_read;
    RG_WriteBlockFn physical_write;
    PAL_BackingFree release;
    PAL_BackingBlock blocks[PAL_BACKING_MAX];
    rg_offset length;
    unsigned count,active;
    volatile unsigned online, epoch;
} PAL_ScreenBacking;
/* Prepare allocates only; the caller must establish physical ownership
 * and finish any VDD registration before activation reads the aperture. */
int pal_screen_backing_prepare(PAL_ScreenBacking *,RG_Device *,
                               PAL_BackingAlloc,PAL_BackingFree);
int pal_screen_backing_activate(PAL_ScreenBacking *,unsigned epoch);
RG_Device *pal_screen_backing_mirror(PAL_ScreenBacking *);
void pal_screen_backing_suspend(PAL_ScreenBacking *);
/* Pass the ownership epoch observed before beginning the replay. */
int pal_screen_backing_resume(PAL_ScreenBacking *,unsigned epoch);
void pal_screen_backing_release(PAL_ScreenBacking *);
#endif
