#ifndef PAL_DDI_BIND_H
#define PAL_DDI_BIND_H
#include "pal_planar_bitmap.h"

/* Shared target binding. OS validates the live screen and copies a DDB
 * header before calling; the original operand token is never dereferenced
 * here. The caller owns all storage and selector I/O for the operation. */
typedef struct PAL_DDIMemory {
    void *cookie;
    PAL_DDBRead read;
    PAL_DDBWrite write;
} PAL_DDIMemory;

typedef union PAL_DDIBitmapStorage {
    struct {
        PAL_BitmapAddress map;
        const PAL_DDIMemory *io;
    } packed;
    PAL_PlanarBitmap planar;
} PAL_DDIBitmapStorage;

/* Optional platform acceleration of the packed logical byte stream.
 * Context is the validated PAL_BitmapAddress. These optional callbacks
 * are not used for planar buffers, which use the selector-byte provider. */
typedef struct PAL_DDIPackedOps {
    RG_VramOps small_ops, huge_ops;
    RG_ReadBlockFn read_block;
    RG_WriteBlockFn write_block;
} PAL_DDIPackedOps;

/* Header-only format admission, also used for RealizeObject/ColorInfo
 * when GDI has not allocated any backing bits. Zero means unsupported. */
RG_PixelFormat pal_ddi_memory_format(RG_PixelFormat,unsigned,unsigned);

/* NULL bitmap means screen. A memory target needs a distinct nonzero
 * token, storage and I/O. Returns NULL without accessing pixels on
 * failure. For packed surfaces fast may be NULL (selector-byte default).
 * Screen lookup/liveness, FAR copies and cursor policy belong to caller. */
RG_Device *pal_ddi_bind_target(RG_Device *screen, PAL_U32 screen_token,
    PAL_U32 token, const PAL_BITMAP16 *bitmap, RG_Device *memory,
    PAL_DDIBitmapStorage *storage, const PAL_DDIMemory *io,
    const PAL_DDIPackedOps *fast);
/* Normalize source identity after successful target binding. A NULL
 * storage argument denotes the screen. Identical memory views return
 * destination for overlap-safe rendering; conflicting views return NULL.
 * Both bindings must belong to the same selector address space. */
RG_Device *pal_ddi_alias_source(RG_Device *dest,
    const PAL_DDIBitmapStorage *dst, RG_Device *source,
    const PAL_DDIBitmapStorage *src, int same_token);
#endif
