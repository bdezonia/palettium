/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vmm_guest.h"

PAL_VgaGuestVm *pal_win31_guest_binding(const RG_VideoMap *map,
                     PAL_Win31GuestLookup lookup,void *cookie,RG_VideoVmRef ref)
{
    RG_VideoContext *slot=rg_video_map_guest(map,ref);
    const PAL_Win31GuestBinding *binding;
    PAL_VgaGuestVm *guest;
    if(!slot || !lookup) return 0;
    binding=lookup(cookie,ref);
    if(!binding || binding->ref.handle!=ref.handle ||
       binding->ref.generation!=ref.generation || !binding->guest) return 0;
    guest=binding->guest;
    if(rg_video_map_guest(map,ref)!=slot ||
       guest->memory.slot!=slot || guest->memory.owner!=slot->owner ||
       guest->memory.storage_identity!=slot->storage) return 0;
    return guest;
}
