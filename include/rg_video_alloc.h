#ifndef RG_VIDEO_ALLOC_H
#define RG_VIDEO_ALLOC_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_store.h"

/* Serialized, caller-owned provider. Acquire returns nonzero whenever
 * a resource requiring release was obtained, even if the resulting
 * store is unusable. Zero guarantees no outstanding resource.
 * Release returns nonzero only when the entire resource is retired;
 * on failure the original lease is retained for retry. Neither
 * operation may access hardware. Each live lease is independent.
 * The store object and provider cookie stay at stable addresses. */
typedef struct RG_VideoStoreAllocator {
    void *cookie;
    int (*acquire)(void *,rg_offset,RG_VideoStore *);
    int (*release)(void *,RG_VideoStore *);
} RG_VideoStoreAllocator;
#endif
