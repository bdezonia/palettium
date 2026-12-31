/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_system.h"
#include "pal_vdd_native_pages.h"
#include "pal_v86_native.h"
#include <string.h>

/* No implicit hardware selection. The RAW build recipe explicitly
 * selects VGA or ET4000AX 1 MiB, a restricted lab profile. */
#ifdef PAL_PRIVATE_GUEST_LAB
static PAL_VddPrivatePlatform platform;
extern unsigned long PAL_LIFE_CALL pal_guest_system_ms(void);
extern unsigned long PAL_LIFE_CALL pal_ret_native_debug(void);

extern unsigned long PAL_LIFE_CALL pal_b8_map(unsigned long,unsigned long);
extern unsigned long PAL_LIFE_CALL pal_b8_close(unsigned long);
extern unsigned long PAL_LIFE_CALL pal_b8_nul(void);
static unsigned long ram_frame(rg_u8 *ram)
{
    unsigned long linear=(unsigned long)ram,pte;
    if(linear<0x100000UL || (linear&4095UL) ||
       !pal_win31_v86_pte(&pal_win31_v86_native_io,linear,&pte) ||
       (pte&3UL)!=3UL) return 0;
    return pte&0xfffff000UL;
}

/* Only the registry-checked, scheduled guest can reach this observer.
 * Recheck ownership around the VMM call before reading the control block. */
static int native_status(unsigned long vm,unsigned long *status)
{
    if(!vm || (vm&3UL) || vm>0xfffffff3UL || pal_vdd_sched_reentry() ||
       vm!=pal_vdd_sched_current() || pal_ret_native_debug() ||
       pal_vdd_sched_reentry() || vm!=pal_vdd_sched_current()) return 0;
    *status=*(const volatile unsigned long *)vm;
    return 1;
}
#else
static PAL_VddSystemPlatform platform;
#endif
/* Resident assembly returns the relocated linear address of the
 * system-only unsupported-grab endpoint. Not a grabber implementation. */
extern unsigned long PAL_LIFE_CALL pal_vdd_lab_grab_address(void);
int pal_vdd_platform_config(PAL_VddSelectedConfig *cfg)
{
    PAL_VddSystemBoard board;
    memset(&board,0,sizeof(board));
#if defined(PAL_VDD_BOARD_ET4K) && !defined(PAL_VDD_BOARD_VGA)
    if(!pal_vdd_system_board_et4k(&board)) return 0;
#elif defined(PAL_VDD_BOARD_VGA) && !defined(PAL_VDD_BOARD_ET4K)
    if(!pal_vdd_system_board_vga(&board)) return 0;
#else
    /* Native inventory compiles individual C units without a board.
     * An unselected build must veto, never guess the attached card. */
    (void)cfg; return 0;
#endif
#ifdef PAL_PRIVATE_GUEST_LAB
    platform.text_page.map=pal_b8_map;
    platform.text_page.close=pal_b8_close;
    platform.text_page.nul=pal_b8_nul;
    platform.text_page.frame=ram_frame;
    platform.system_ms=pal_guest_system_ms;
    platform.undebugged_status=native_status;
    return pal_win31_vdd_private_config(&platform,pal_win31_vdd_selected_runtime(),
        &board,&pal_win31_vdd_native_pages,&pal_win31_v86_native_io,
        pal_vdd_lab_grab_address(),pal_win31_v86_vm_high,cfg);
#else
    return pal_win31_vdd_system_config(&platform,pal_win31_vdd_selected_runtime(),
        &board,&pal_win31_vdd_native_pages,&pal_win31_v86_native_io,
        pal_vdd_lab_grab_address(),cfg);
#endif
}
