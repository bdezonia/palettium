#ifndef RG_VIDEO_STORE_H
#define RG_VIDEO_STORE_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "rgfx.h"

/* Caller-owned independent raw video backing, accessed in bounded chunks
 * with at least 32-bit offsets. Unlike renderer byte callbacks these
 * return status; incomplete I/O must fail. No hardware access from
 * backing callbacks, no retained scratch pointer. The OS adapter owns
 * storage lifetime, mapping and synchronization. Capacity is exact. */
typedef struct RG_VideoStore {
    void *cookie;
    rg_offset capacity;
    int (*read)(void *, rg_offset, rg_u8 *, unsigned);
    int (*write)(void *, rg_offset, const rg_u8 *, unsigned);
} RG_VideoStore;

#endif
