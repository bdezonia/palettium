/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_owner.h"
#include <stddef.h>

static int initialized(const RG_VideoOwner *owner)
{
    return owner && owner->phase >= RG_VIDEO_IDLE &&
           owner->phase <= RG_VIDEO_FAULT;
}

RG_VideoResult rg_video_owner_init(RG_VideoOwner *owner,
                                   const RG_VideoOps *ops, void *hardware)
{
    if (!owner || owner->phase != RG_VIDEO_UNINITIALIZED || !ops ||
        !ops->quiesce || !ops->capture || !ops->restore)
        return RG_VIDEO_INVALID;
    owner->ops = *ops;
    owner->hardware = hardware;
    owner->current = NULL;
    owner->phase = RG_VIDEO_IDLE;
    return RG_VIDEO_OK;
}

RG_VideoResult rg_video_attach(RG_VideoOwner *owner, RG_VideoContext *ctx,
                              void *storage)
{
    if (!initialized(owner) || !ctx || ctx->owner || !storage)
        return RG_VIDEO_INVALID;
    if (owner->phase == RG_VIDEO_SWITCHING)
        return RG_VIDEO_BUSY;
    ctx->owner = owner;
    ctx->storage = storage;
    ctx->saved = 0;
    return RG_VIDEO_OK;
}

RG_VideoResult rg_video_detach(RG_VideoContext *ctx)
{
    RG_VideoOwner *owner;
    if (!ctx || !initialized(ctx->owner))
        return RG_VIDEO_INVALID;
    owner = ctx->owner;
    if (owner->phase == RG_VIDEO_SWITCHING || owner->current == ctx)
        return RG_VIDEO_BUSY;
    ctx->owner = NULL;
    ctx->storage = NULL;
    ctx->saved = 0;
    return RG_VIDEO_OK;
}

RG_VideoResult rg_video_set_saved(RG_VideoContext *ctx, int valid)
{
    RG_VideoOwner *owner;
    if (!ctx || !initialized(ctx->owner))
        return RG_VIDEO_INVALID;
    owner = ctx->owner;
    if (owner->phase == RG_VIDEO_SWITCHING || owner->current == ctx)
        return RG_VIDEO_BUSY;
    ctx->saved = valid != 0;
    ++ctx->snapshot_serial;
    return RG_VIDEO_OK;
}

int rg_video_can_physical(const RG_VideoContext *ctx)
{
    return ctx && initialized(ctx->owner) &&
           ctx->owner->phase == RG_VIDEO_OWNED && ctx->owner->current == ctx;
}

int rg_video_can_virtual(const RG_VideoContext *ctx)
{
    return ctx && initialized(ctx->owner) && ctx->saved &&
           ctx->owner->phase != RG_VIDEO_SWITCHING && ctx->owner->current != ctx;
}

static RG_VideoResult fail(RG_VideoOwner *owner, RG_VideoResult result)
{
    owner->phase = RG_VIDEO_FAULT;
    return result;
}

RG_VideoResult rg_video_switch(RG_VideoOwner *owner, RG_VideoContext *next)
{
    RG_VideoContext *old;
    if (!initialized(owner))
        return RG_VIDEO_INVALID;
    if (owner->phase == RG_VIDEO_SWITCHING)
        return RG_VIDEO_BUSY;
    if (owner->phase == RG_VIDEO_FAULT)
        return RG_VIDEO_FAULTED;
    if (next && next->owner != owner)
        return RG_VIDEO_INVALID;
    old = owner->current;
    if (next == old)
        return RG_VIDEO_OK;
    if (next && !next->saved)
        return RG_VIDEO_NO_SNAPSHOT;

    /* Revoke before the first callback, including quiesce. No other
     * physical grants (or virtual access to images) during the transaction. */
    owner->phase = RG_VIDEO_SWITCHING;
    owner->current = NULL;
    if (old) {
        old->saved = 0;
        if (!owner->ops.quiesce(owner->hardware, old->storage))
            return fail(owner, RG_VIDEO_QUIESCE_FAILED);
        if (!owner->ops.capture(owner->hardware, old->storage))
            return fail(owner, RG_VIDEO_CAPTURE_FAILED);
        old->saved = 1;
        ++old->snapshot_serial;
    }
    if (next) {
        if (!owner->ops.restore(owner->hardware, next->storage))
            return fail(owner, RG_VIDEO_RESTORE_FAILED);
        /* A physical owner can change state immediately. Its prior image
         * is not authoritative, even if no video access has yet occurred. */
        next->saved = 0;
        owner->current = next;
        owner->phase = RG_VIDEO_OWNED;
    } else {
        owner->phase = RG_VIDEO_IDLE;
    }
    return RG_VIDEO_OK;
}

RG_VideoResult rg_video_recover(RG_VideoOwner *owner)
{
    if (!initialized(owner))
        return RG_VIDEO_INVALID;
    if (owner->phase == RG_VIDEO_SWITCHING)
        return RG_VIDEO_BUSY;
    if (owner->phase != RG_VIDEO_FAULT || !owner->ops.reset)
        return RG_VIDEO_INVALID;
    owner->phase = RG_VIDEO_SWITCHING;
    if (!owner->ops.reset(owner->hardware))
        return fail(owner, RG_VIDEO_RESET_FAILED);
    owner->phase = RG_VIDEO_IDLE;
    return RG_VIDEO_OK;
}
