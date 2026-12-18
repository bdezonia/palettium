#ifndef PAL_WIN31_VDD_BUS_H
#define PAL_WIN31_VDD_BUS_H
/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_fence.h"
#include "vga_owner_map.h"

/* Resident ring-0 bus, never an application selector or a guest API.
 * MapPhysToLinear is a session-lifetime DS offset. No client can obtain
 * it through this interface. This mapping is NOT a VM aperture grant. */
unsigned long PAL_LIFE_CALL pal_vdd_os_map_resident_a000(void);
unsigned long PAL_LIFE_CALL pal_vdd_os_map_resident_b800(void);
unsigned PAL_LIFE_CALL pal_vdd_os_in8(unsigned);
void PAL_LIFE_CALL pal_vdd_os_out8(unsigned,unsigned);
void PAL_LIFE_CALL pal_vdd_os_out16(unsigned,unsigned);
void PAL_LIFE_CALL pal_vdd_os_read8s(unsigned long,rg_u8 *,unsigned);
void PAL_LIFE_CALL pal_vdd_os_write8s(unsigned long,const rg_u8 *,unsigned);

typedef enum PAL_VddBusPhase {
    PAL_VDD_BUS_EMPTY=0,PAL_VDD_BUS_IDLE,PAL_VDD_BUS_ACTIVE,
    PAL_VDD_BUS_FAULT,PAL_VDD_BUS_CLOSED
} PAL_VddBusPhase;
typedef struct PAL_Win31VddBus {
    PAL_VgaPlaneIo io;
    PAL_VgaLiveIo live;
    const PAL_Win31VddControlContext *control;
    const PAL_Win31VddFence *fence;
    unsigned long linear,linear_b800,current;
    PAL_VddBusPhase phase;
} PAL_Win31VddBus;

/* Once in actual selected Device_Init, after registered resources.
 * Does not read or write hardware. Mapping stays resident at teardown.
 * Keep this stable object as the same binding used by all VGA/ET4K
 * context data. No arbitrary physical address accepted. */
int pal_win31_vdd_bus_init(PAL_Win31VddBus *,const PAL_Win31VddControlContext *);

/* Inside the actual nonblocking switch/bootstrap transaction, AFTER
 * its all-VM fence. Fresh audit verifies closed V86 mappings; existing
 * fence scope must remain valid. Use io only for resident operations
 * (capture/restore/register/plane transfers), never while a VM runs.
 * End is mandatory even on shared algorithm failure. Pass completed=1
 * only after the real algorithm succeeds; end refuses a latched bus
 * failure (byte port callbacks themselves cannot return failure).
 * End MUST succeed before owner publication/VM route arm. */
int pal_win31_vdd_bus_begin(PAL_Win31VddBus *,const PAL_Win31VddFence *);
int pal_win31_vdd_bus_end(PAL_Win31VddBus *,int completed);
void pal_win31_vdd_bus_close(PAL_Win31VddBus *);
#endif
