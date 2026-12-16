/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_vm.h"
#include <stddef.h>

/* Separate translation unit: the native lifetime-only probes need
 * neither this initial owner transition nor a hardware capture path. */
RG_VideoResult rg_video_capture_initial(RG_VideoOwner *o,RG_VideoContext *s,
                                        RG_VideoInitialCapture capture,void *cookie)
{
    if(!o || !s || !capture || s->owner!=o || !s->storage)
        return RG_VIDEO_INVALID;
    if(o->phase==RG_VIDEO_SWITCHING) return RG_VIDEO_BUSY;
    if(o->phase==RG_VIDEO_FAULT) return RG_VIDEO_FAULTED;
    if(o->phase!=RG_VIDEO_IDLE || o->current || s->saved || s->snapshot_serial)
        return RG_VIDEO_INVALID;
    /* There is no outgoing granted client: platform already stopped
     * all producers and fenced all mappings. Initial capture must not
     * invoke ordinary quiesce/capture or establish a physical grant. */
    o->phase=RG_VIDEO_SWITCHING;
    if(!capture(cookie,s->storage)) {
        o->phase=RG_VIDEO_FAULT;
        return RG_VIDEO_CAPTURE_FAILED;
    }
    s->saved=1;
    ++s->snapshot_serial;
    o->phase=RG_VIDEO_IDLE;
    return RG_VIDEO_OK;
}

int rg_video_vm_bootstrap_eligible(const RG_VideoVmRegistry *r,RG_VideoVmRef ref)
{
    const RG_VideoVm *p=rg_video_vm_resolve(r,ref);
    return p && r->system==p && r->head==p && !p->next &&
           r->last_generation==1UL && ref.generation==1UL &&
           p->state==RG_VM_CREATING && p->slot->storage &&
           !p->slot->saved && !p->slot->snapshot_serial &&
           r->owner->phase==RG_VIDEO_IDLE && !r->owner->current;
}
RG_VideoResult rg_video_vm_capture_initial(RG_VideoVmRegistry *r,RG_VideoVmRef ref,
                                          RG_VideoInitialCapture capture,void *cookie)
{
    if(!rg_video_vm_bootstrap_eligible(r,ref) || !capture) return RG_VIDEO_INVALID;
    return rg_video_capture_initial(r->owner,r->system->slot,capture,cookie);
}
