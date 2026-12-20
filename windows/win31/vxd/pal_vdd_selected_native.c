/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_selected.h"
#include "pal_vdd_ingress.h"

/* Actual resident DDB instances, not probe or test globals. */
PAL_Win31VddControlContext pal_vdd_control_context;
PAL_Win31VddIoContext pal_vdd_io_context;
PAL_Win31VddSwitch pal_vdd_switch_context;
static PAL_VddSelected selected;
static volatile unsigned shutdown_failed;

#ifdef PAL_VDD_LAB_COM2
static void terminal_result(unsigned long message,unsigned rc)
{
    unsigned flags=(selected.runtime.booted?1u:0u)|(selected.runtime.failed?2u:0u)|
                   (selected.runtime.entry_restored?4u:0u);
    PAL_TRACE_TERMINAL(message,rc,flags,selected.runtime.map.phase);
}
#else
#define terminal_result(m,r) ((void)0)
#endif

unsigned PAL_LIFE_CALL pal_vdd_control_dispatch_native(const PAL_VddControlFrame *f)
{
    unsigned rc,exit;
    if(!f) { PAL_TRACE(0x10u,0xffu); PAL_TRACE_FREEZE(2u); return PAL_VDD_CONTROL_FATAL; }
    exit=f->eax==PAL_VM_SYS_VM_TERMINATE || f->eax==PAL_VM_SYSTEM_EXIT ||
         f->eax==PAL_VM_SYS_CRITICAL_EXIT;
    /* Leave the actual failure visible during subsequent exit callbacks. */
    if(exit) PAL_TRACE_FREEZE(4u);
    else PAL_TRACE_CONTROL(f->eax);
    if(!pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_CONTROL,f->eax,f->ebx,f)) {
        /* VMM is already exiting. Nested failure must not invoke the
         * fatal handler recursively or attempt an unsafe restore. */
        if(exit) {
            shutdown_failed=1; selected.runtime.failed=1;
            PAL_TRACE_EXIT(PAL_EXIT_INGRESS);
            terminal_result(f->eax,PAL_VDD_CONTROL_FATAL);
            return PAL_VDD_CONTROL_OK;
        }
        PAL_TRACE(0x1eu,f->eax); PAL_TRACE_FREEZE(2u);
        return PAL_VDD_CONTROL_FATAL;
    }
    rc=pal_win31_vdd_selected_control(&selected,&pal_vdd_control_context,
        &pal_vdd_io_context,&pal_vdd_switch_context,&pal_vdd_page_route,
        &pal_vdd_public_context,&pal_vdd_pm_context,pal_vdd_platform_config,f);
    if(!pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_CONTROL)) {
        if(exit) PAL_TRACE_EXIT(PAL_EXIT_LEAVE);
        rc=PAL_VDD_CONTROL_FATAL;
    }
    if(rc!=PAL_VDD_CONTROL_OK) PAL_TRACE_FREEZE(rc);
    else PAL_TRACE(0x19u,f->eax);
    if(f->eax==PAL_VM_SYSTEM_EXIT && rc==PAL_VDD_CONTROL_OK)
        PAL_TRACE_EXIT(selected.runtime.failed?PAL_EXIT_FAILED:
            (selected.runtime.entry_restored && !selected.runtime.booted?0x40u:0x20u));
    if(exit && rc!=PAL_VDD_CONTROL_OK) {
        PAL_TRACE_EXIT(f->eax==PAL_VM_SYS_VM_TERMINATE?PAL_EXIT_TERM_RC:
            (f->eax==PAL_VM_SYSTEM_EXIT?PAL_EXIT_SYSTEM_RC:PAL_EXIT_CRIT_RC));
        /* Exit notifications cannot fail; retain failed state and
         * permit VMM teardown. This is NOT a restored-hardware claim. */
        shutdown_failed=1; selected.runtime.failed=1;
        terminal_result(f->eax,rc); return PAL_VDD_CONTROL_OK;
    }
    if(exit) terminal_result(f->eax,rc);
    return rc;
}

PAL_Win31VddRuntime *pal_win31_vdd_selected_runtime(void) { return &selected.runtime; }
