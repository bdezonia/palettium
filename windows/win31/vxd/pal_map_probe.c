/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_map_probe.h"
#include <stddef.h>
#ifdef __WATCOMC__
typedef char state_size[(sizeof(PAL_MapProbe)==92)?1:-1];
typedef char frame_size[(sizeof(PAL_QueryFrame)==32 &&
    offsetof(PAL_QueryFrame,eax)==28 && offsetof(PAL_QueryFrame,edi)==0)?1:-1];
#endif
#define PTE_FRAME 0xfffff000UL
#define PTE_PRESENT 1UL
#define PTE_ACCESS 7UL
enum { ATTACHED=1, LIVE, TERMINATING, STOPPED, QUARANTINE };

static PAL_MapGuest *find(PAL_MapProbe *p,unsigned long vm)
{
    unsigned i;
    if(vm) for(i=0;i<2;++i) if(p->guest[i].vm==vm) return &p->guest[i];
    return NULL;
}
static int area_valid(unsigned long a)
{
    return a>=0x10000UL && a<=0x9f000UL && (a&4095UL)==0;
}
static int map_nul(PAL_MapProbe *p,unsigned long vm,int first)
{
    unsigned long entry=0;
    if(!p->nul || !area_valid(p->area) || !vm ||
       !pal_map_native_map(p->nul,vm,p->area>>12) ||
       !pal_map_native_pte(vm,p->area,&entry) ||
       !(entry&PTE_PRESENT)) return 0;
    if(first) p->nul_frame=entry&PTE_FRAME;
    return (entry&PTE_FRAME)==p->nul_frame;
}
static void init_guest(PAL_MapProbe *p,PAL_MapGuest *g,unsigned long vm)
{
    rg_u8 *linear=NULL,*checked=NULL;
    unsigned long address,src=0,dst=0;
    unsigned i;
    g->vm=vm; g->gen=++p->generation; g->stage=ATTACHED;
    g->block=pal_mem_native_allocate(NULL,1,&linear);
    if(!g->block || g->block==p->nul || !linear ||
       pal_mem_native_info(NULL,g->block,&checked)!=1 || checked!=linear) goto failed;
    address=(unsigned long)linear;
    if(address<0x400000UL || (address&4095UL)) goto failed;
    if(!pal_map_native_pte(0,address,&src) || !(src&PTE_PRESENT) ||
       (src&PTE_FRAME)==p->nul_frame) goto failed;
    /* Entire owned fixed page is initialized. Never write V86 memory,
     * UMB, physical/MMIO, or the system null page. */
    for(i=0;i<PAL_M_BYTES;++i) linear[i]=(rg_u8)PAL_M_VALUE(g->gen,i);
    /* A failed mapping attempt is still treated as potentially live
     * until a verified NUL remap has removed the reference. */
    g->attempted=1;
    if(!pal_map_native_map(g->block,vm,p->area>>12) ||
       !pal_map_native_pte(vm,p->area,&dst) ||
       (dst&PTE_ACCESS)!=PTE_ACCESS ||
       (src&PTE_FRAME)!=(dst&PTE_FRAME)) goto failed;
    g->verified=1;
    return;
failed:
    p->fault=1;
}
static void stop_guest(PAL_MapProbe *p,PAL_MapGuest *g)
{
    if(g->stage==STOPPED || g->stage==QUARANTINE) return;
    g->stage=STOPPED;
    if(g->attempted) {
        if(!map_nul(p,g->vm,0)) {
            p->fault=1; g->stage=QUARANTINE; return;
        }
        g->attempted=0;
        if(p->revoked<255UL) ++p->revoked; else p->fault=1;
    }
}
static void retire_guest(PAL_MapProbe *p,PAL_MapGuest *g)
{
    /* Never free a possibly referenced block. Do not call map services
     * late in Destroy_VM; revoke at VM_Not_Executeable instead. */
    if(g->attempted || g->stage==QUARANTINE) { p->fault=1; return; }
    if(g->block && (g->block==p->nul || !pal_mem_native_free(NULL,g->block))) {
        p->fault=1; g->stage=QUARANTINE; return;
    }
    if(g->block) {
        if(p->released<255UL) ++p->released; else p->fault=1;
    }
    g->vm=g->gen=g->block=g->verified=g->stage=0;
}
int PAL_LIFE_CALL pal_map_control(PAL_MapProbe *p,unsigned long msg,
                                 unsigned long vm,unsigned long checked)
{
    PAL_MapGuest *g;
    unsigned i;
    if(!p) return msg==PAL_VM_DEVICE_INIT?PAL_Q_FAIL:PAL_Q_OK;
    if(msg==PAL_VM_DEVICE_INIT) {
        if(p->requested) return PAL_Q_OK;
        if(!vm || vm!=checked) return PAL_Q_FAIL;
        p->system=vm; p->requested=1;
        p->area=pal_map_native_reserve();
        if(!area_valid(p->area)) p->fault=1;
        return PAL_Q_INSTALL;
    }
    if(!p->requested) return PAL_Q_OK;
    if(msg==PAL_VM_SYS_VM_INIT && !p->closing && !p->system_ok && !p->fault) {
        if(vm!=p->system) p->fault=1;
        else {
            p->nul=pal_map_native_nul();
            if(map_nul(p,vm,1)) p->system_ok=1; else p->fault=1;
        }
    }
    if(msg==PAL_VM_SYS_VM_TERMINATE || msg==PAL_VM_SYSTEM_EXIT ||
       msg==PAL_VM_SYS_CRITICAL_EXIT) { p->closing=1; return PAL_Q_OK; }
    if(p->closing || !vm || vm==p->system) return PAL_Q_OK;
    g=find(p,vm);
    if(msg==PAL_VM_CREATE && p->system_ok && !p->closing) {
        if(g) { p->fault=1; return PAL_Q_OK; }
        /* Explicit initial mapping even if private backing unavailable.
         * System never holds a guest-private page. */
        if(!map_nul(p,vm,0)) { p->fault=1; return PAL_Q_OK; }
        if(p->fault) return PAL_Q_OK;
        if(p->generation==65535UL) { p->fault=1; return PAL_Q_OK; }
        for(i=0;i<2;++i) if(!p->guest[i].vm) {
            init_guest(p,&p->guest[i],vm); return PAL_Q_OK;
        }
        p->fault=1;
    } else if(g && msg==PAL_VM_INIT && g->stage==ATTACHED && g->verified)
        g->stage=LIVE;
    else if(g && msg==PAL_VM_TERMINATE && g->stage==LIVE)
        g->stage=TERMINATING; /* not executable notice performs actual revoke */
    else if(g && msg==PAL_VM_NOT_EXECUTABLE) stop_guest(p,g);
    else if(g && msg==PAL_VM_DESTROY) retire_guest(p,g);
    return PAL_Q_OK;
}
static unsigned low(unsigned long x) { return (unsigned)(x&0xffffUL); }
static void put(unsigned long *x,unsigned v) { *x=(*x&~0xffffUL)|(v&0xffffu); }
int PAL_LIFE_CALL pal_map_reply(const PAL_MapProbe *p,unsigned long vm,PAL_QueryFrame *f)
{
    const PAL_MapGuest *g=NULL;
    unsigned i,flags=0;
    if(!p || !f || !p->requested || low(f->eax)!=PAL_M_AX ||
       low(f->ebx)!=PAL_M_BX || low(f->ecx)!=PAL_M_CX || low(f->edx)!=PAL_M_DX ||
       low(f->esi)!=PAL_M_VERSION || low(f->edi)!=PAL_M_DI) return 0;
    if(vm) for(i=0;i<2;++i) if(p->guest[i].vm==vm) g=&p->guest[i];
    if(area_valid(p->area)) flags|=PAL_M_RESERVED;
    if(p->system_ok) flags|=PAL_M_SYSTEM_NUL;
    if(g && g->verified && g->attempted && g->stage==LIVE && !p->closing) flags|=PAL_M_LIVE;
    if(p->fault || p->closing) flags|=PAL_M_FAULT;
    put(&f->eax,PAL_M_REPLY); put(&f->ebx,PAL_M_VERSION); put(&f->ecx,flags);
    put(&f->edx,g?low(g->gen):0);
    put(&f->esi,flags==PAL_M_OK?low(p->area>>4):0);
    put(&f->edi,low((p->released<<8)|p->revoked));
    return 1;
}
