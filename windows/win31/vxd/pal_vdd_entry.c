/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_ingress.h"
#include "pal_vdd_entry.h"
#include "pal_vdd_context.h"
#include <stddef.h>
#include <limits.h>

#ifdef __WATCOMC__
typedef char control_frame_dwords[sizeof(PAL_VddControlFrame)==36?1:-1];
typedef char control_frame_eax[offsetof(PAL_VddControlFrame,eax)==28?1:-1];
typedef char control_frame_flags[offsetof(PAL_VddControlFrame,eflags)==32?1:-1];
#endif

static unsigned control_failed(PAL_Win31VddControlContext *c,unsigned result)
{
    c->stage=PAL_VDD_START_FAILED;
    pal_win31_vdd_native_close(c->native);
    return result;
}

unsigned pal_win31_vdd_control_step(PAL_Win31VddControlContext *c,
                                           const PAL_VddControlFrame *f)
{
    unsigned rc,ok=1,early,shutdown;
    unsigned long msg;
    if(!c || !f || !c->native || !c->route)
        return PAL_VDD_CONTROL_FATAL;
    if(c->busy) return control_failed(c,PAL_VDD_CONTROL_FATAL);
    msg=f->eax;
    early=msg<=PAL_VM_INIT_COMPLETE;
    shutdown=msg==PAL_VM_SYSTEM_EXIT ||
             msg==PAL_VM_SYS_CRITICAL_EXIT;
    /* Shutdown notifications still reach the real router after a failure;
     * no grant or successful new initialization can be recovered here. */
    if((c->stage==PAL_VDD_START_FAILED || c->stage==PAL_VDD_START_EXIT) && !shutdown)
        return early?PAL_VDD_CONTROL_VETO:PAL_VDD_CONTROL_FATAL;
    c->busy=1;
    switch(msg) {
    case PAL_VM_SYS_CRITICAL_INIT:
        ok=c->stage==PAL_VDD_START_EMPTY &&
           pal_win31_vdd_native_reserve(c->native,msg,f->ebx,
               c->ports,c->attest,c->attest_cookie);
        if(ok) c->stage=PAL_VDD_START_RESERVED;
        break;
    case PAL_VM_DEVICE_INIT:
        ok=c->stage==PAL_VDD_START_RESERVED &&
           pal_win31_vdd_native_register(c->native,msg,f->ebx);
        if(ok) c->stage=PAL_VDD_START_HOOKED;
        break;
    case PAL_VM_INIT_COMPLETE:
        ok=c->stage==PAL_VDD_START_HOOKED &&
           f->ebx==c->native->system && pal_win31_vdd_native_registered(c->native);
        if(ok) c->stage=PAL_VDD_START_CHECKED;
        break;
    case PAL_VM_SYS_VM_INIT:
        ok=c->stage==PAL_VDD_START_CHECKED &&
           f->ebx==c->native->system && pal_win31_vdd_native_registered(c->native);
        if(ok) c->stage=PAL_VDD_START_SYSTEM_INIT;
        break;
    default: break;
    }
    if(!ok) {
        c->busy=0;
        return control_failed(c,early?PAL_VDD_CONTROL_VETO:PAL_VDD_CONTROL_FATAL);
    }
    /* Let the real System_Exit route restore hardware using the
     * still registered bus/fence. Sys_VM_Terminate is notification,
     * not revocation: real-mode cleanup can continue executing. */
    rc=c->route(c->route_cookie,f);
    if(shutdown) {
        pal_win31_vdd_native_close(c->native);
        if(c->stage!=PAL_VDD_START_FAILED) c->stage=PAL_VDD_START_EXIT;
    }
    c->busy=0;
    if(!shutdown && c->stage==PAL_VDD_START_FAILED)
        return PAL_VDD_CONTROL_FATAL;
    if(early || msg==PAL_VM_SYS_VM_INIT) {
        /* The trusted platform route must not close/invalidate the
         * registration and then report successful startup. */
        if(rc==PAL_VDD_CONTROL_OK &&
           (msg==PAL_VM_SYS_CRITICAL_INIT?
            (c->native->closed || c->native->error!=PAL_VDD_NATIVE_NONE ||
             c->native->resources.phase!=PAL_VDD_RES_RESERVED):
            !pal_win31_vdd_native_registered(c->native)))
            return control_failed(c,PAL_VDD_CONTROL_FATAL);
        if(rc!=PAL_VDD_CONTROL_OK)
            return control_failed(c,early && rc==PAL_VDD_CONTROL_VETO?
                                  PAL_VDD_CONTROL_VETO:PAL_VDD_CONTROL_FATAL);
        if(msg==PAL_VM_SYS_VM_INIT) c->stage=PAL_VDD_START_SYSTEM;
    }
    if(rc>PAL_VDD_CONTROL_VETO)
        return control_failed(c,PAL_VDD_CONTROL_FATAL);
    return rc;
}

int pal_win31_vdd_io_complete(const PAL_Win31VddIoContext *c,
                         unsigned long *acc,unsigned long vm,
                         unsigned long type,unsigned long port)
{
    PAL_Win31IoTrap io;
    const PAL_VgaResourcePorts *ports;
    const RG_VideoVm *system,*entry;
    if(!c || !acc || !c->native || !c->map ||
       !c->verify_current || !vm || port>0xffffUL)
        return 0;
#if ULONG_MAX > 0xffffffffUL
    if(*acc>0xffffffffUL || vm>0xffffffffUL || type>0xffffffffUL) return 0;
#endif
    if(type!=PAL_WIN31_IO_BYTE_IN && type!=PAL_WIN31_IO_BYTE_OUT &&
       type!=PAL_WIN31_IO_WORD_OUT) return 0;
    /* No access to map/registry until verified current serialized scope. */
    if(!c->verify_current(c->proof_cookie,vm)) return 0;
    if(!pal_win31_vdd_native_registered(c->native) ||
       !rg_video_map_ready(c->map)) return 0;
    system=c->map->registry->system;
    if(!system || system->ref.handle!=c->native->system ||
       rg_video_vm_find(c->map->registry,c->native->system)!=system)
        return 0;
    ports=&c->native->resources.ports;
    if(!pal_vga_resource_ports_contains(ports,(unsigned)port)) return 0;
    if(type==PAL_WIN31_IO_WORD_OUT &&
       (port==0xffffUL || !pal_vga_resource_ports_contains(ports,(unsigned)(port+1))))
        return 0;
    entry=rg_video_vm_find(c->map->registry,vm);
    if(!entry) return 0;
    if(rg_video_map_physical(c->map,entry->ref)) {
        if(!c->physical || !c->physical->bus || !c->physical->bus->control ||
           c->physical->bus->control->native!=c->native) return 0;
        return pal_win31_vdd_context_port(c->physical,c->map,vm,type,(unsigned)port,acc);
    }
    if(!c->lookup) return 0;
    io.eax=*acc; io.ebx=vm; io.ecx=type; io.edx=port;
    if(pal_win31_io_dispatch(c->map,c->lookup,c->lookup_cookie,&io)!=PAL_WIN31_IO_HANDLED)
        return 0;
    if(type==PAL_WIN31_IO_BYTE_IN) *acc=io.eax;
    return 1;
}

int PAL_LIFE_CALL pal_vdd_io_dispatch_native(unsigned long *acc,
                         unsigned long vm,unsigned long type,unsigned long port)
{
    int ok;
    if(!pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_IO,vm,port,0)) { PAL_TRACE(0x61u,port); PAL_TRACE_FREEZE(2u); return 0; }
    ok=pal_win31_vdd_io_complete(&pal_vdd_io_context,acc,vm,type,port);
    ok=pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_IO) && ok;
    if(!ok) { PAL_TRACE(0x61u,port); PAL_TRACE_FREEZE(2u); }
    return ok;
}
