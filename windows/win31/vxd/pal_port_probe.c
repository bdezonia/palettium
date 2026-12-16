/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_port_probe.h"
#include <stddef.h>
#ifdef __WATCOMC__
typedef char port_state_size[(sizeof(PAL_PortProbe)==60)?1:-1];
typedef char port_frame_size[(sizeof(PAL_QueryFrame)==32 &&
    offsetof(PAL_QueryFrame,eax)==28 && offsetof(PAL_QueryFrame,edi)==0)?1:-1];
#endif

static PAL_PortGuest *find(PAL_PortProbe *p,unsigned long h)
{
    unsigned k;
    if(!h) return NULL;
    for(k=0;k<2u;++k) if(p->guest[k].handle==h) return &p->guest[k];
    return NULL;
}
static void unexpected(PAL_PortProbe *p)
{
    p->fault=1;
    if(p->unexpected<65535UL) ++p->unexpected;
}
int PAL_LIFE_CALL pal_port_control(PAL_PortProbe *p,unsigned long msg,
                                  unsigned long handle,unsigned long queried)
{
    PAL_PortGuest *g;
    unsigned k;
    if(!p) return msg==PAL_VM_DEVICE_INIT?PAL_Q_FAIL:PAL_Q_OK;
    if(msg==PAL_VM_DEVICE_INIT) {
        if(p->requested) return PAL_Q_OK;
        if(!handle || handle!=queried) return PAL_Q_FAIL;
        p->system=handle; p->requested=1;
        p->installed=pal_port_native_install()!=0;
        /* Even refused install gets a separate query for diagnosis.
         * Never disable/replace someone else's port. Hook failure
         * aborts initialization via the existing audited wrapper. */
        return PAL_Q_INSTALL;
    }
    if(!p->requested) return PAL_Q_OK;
    if(msg==PAL_VM_SYSTEM_EXIT || msg==PAL_VM_SYS_CRITICAL_EXIT ||
       msg==PAL_VM_SYS_VM_TERMINATE) {
        p->closing=1; return PAL_Q_OK;
    }
    if(p->closing || !handle || handle==p->system) return PAL_Q_OK;
    g=find(p,handle);
    if(msg==PAL_VM_CREATE) {
        if(g || p->last_generation>=65535UL) { unexpected(p); return PAL_Q_OK; }
        for(k=0;k<2u;++k) if(!p->guest[k].handle) {
            g=&p->guest[k]; g->handle=handle; g->generation=++p->last_generation;
            g->reads=0; g->ready=0; return PAL_Q_OK;
        }
        unexpected(p);
    } else if(msg==PAL_VM_INIT) {
        if(!g || g->ready) unexpected(p);
        else {
            if(p->installed) pal_port_native_local(handle);
            g->ready=1;
        }
    } else if(g && (msg==PAL_VM_TERMINATE || msg==PAL_VM_NOT_EXECUTABLE))
        g->ready=0;
    else if(g && msg==PAL_VM_DESTROY) {
        g->handle=0; g->generation=0; g->ready=0; g->reads=0;
    }
    return PAL_Q_OK;
}
static unsigned low(unsigned long v) { return (unsigned)(v&0xffffUL); }
static void put(unsigned long *v,unsigned x)
{
    *v=(*v&~0xffffUL)|(unsigned long)(x&0xffffu);
}
int PAL_LIFE_CALL pal_port_reply(const PAL_PortProbe *p,unsigned long handle,
                                PAL_QueryFrame *f)
{
    const PAL_PortGuest *g=NULL;
    unsigned k,flags=0;
    if(!p || !p->requested || !f || low(f->eax)!=PAL_P_AX ||
       low(f->ebx)!=PAL_P_BX || low(f->ecx)!=PAL_P_CX || low(f->edx)!=PAL_P_DX ||
       low(f->esi)!=PAL_P_VERSION || low(f->edi)!=PAL_P_DI) return 0;
    if(handle) for(k=0;k<2u;++k) if(p->guest[k].handle==handle) g=&p->guest[k];
    if(p->system) flags|=PAL_P_SYSTEM;
    if(p->installed) flags|=PAL_P_INSTALLED;
    if(g && g->ready && !p->closing) flags|=PAL_P_READY;
    if(p->fault || p->closing || (g && g->reads>65535UL-PAL_P_READS)) flags|=PAL_P_FAULT;
    put(&f->eax,PAL_P_REPLY); put(&f->ebx,PAL_P_VERSION);
    put(&f->ecx,flags); put(&f->edx,g?low(g->generation):0);
    put(&f->esi,g?low(g->reads):0); put(&f->edi,low(p->unexpected));
    return 1;
}

/* This diagnostic is deliberately read-only. Only a scalar byte IN
 * at the dedicated synthetic test port by a current initialized
 * guest contributes evidence. Any other callback invalidates the
 * diagnostic, never forwards or performs I/O. No general unsupported
 * video instruction completion contract is implied. */
unsigned long PAL_LIFE_CALL pal_port_event(PAL_PortProbe *p,unsigned long eax,
    unsigned long ebx,unsigned long ecx,unsigned long edx)
{
    PAL_PortGuest *g;
    if(!p) return 0xffffffffUL;
    g=find(p,ebx);
    if(!p->installed || p->closing || p->fault || !g || !g->ready ||
       ecx!=0 || edx!=PAL_P_PORT || g->reads>=65535UL) {
        unexpected(p);
        /* Test port only: no physical fallback, no instruction
         * emulation. Unsupported accesses make the test invalid. */
        return 0xffffffffUL;
    }
    ++g->reads;
    return (eax&0xffffff00UL)|PAL_P_VALUE(g->generation,g->reads);
}
