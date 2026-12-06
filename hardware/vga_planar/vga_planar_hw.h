#ifndef PAL_VGA_PLANAR_HW_H
#define PAL_VGA_PLANAR_HW_H
#include "rg_hardware.h"
#include "planar4.h"
#include "vga_palette.h"

/* Standard VGA planar mode-12 backend. Not a detector or an OS driver.
 * All callbacks must run under the platform's exclusive video ownership.
 * set_mode12 must explicitly authorize, set and confirm BIOS 12h.
 * Even a partially failed mode attempt requires restore. The caller
 * must supply actual known VRAM and a valid 64KiB A000 aperture. */
typedef struct PAL_VgaPlanarPort {
    PAL_VgaPaletteIo ports;
    rg_u8 (*mem_read)(void *,unsigned);
    void (*mem_write)(void *,unsigned,rg_u8);
    int (*set_mode12)(void *);
    void (*restore)(void *);
} PAL_VgaPlanarPort;

/* Last startup checkpoint, retained through rollback for platform logs. */
#define PAL_VGA_PLANAR_IDLE 0u
#define PAL_VGA_PLANAR_BIOS 1u
#define PAL_VGA_PLANAR_LAYOUT 2u
#define PAL_VGA_PLANAR_REGISTERS 3u
#define PAL_VGA_PLANAR_PALETTE 4u
#define PAL_VGA_PLANAR_STORAGE 5u
#define PAL_VGA_PLANAR_OK 6u
typedef struct PAL_VgaPlanarHardware {
    PAL_VgaPlanarPort io;
    unsigned long installed_bytes;
    PAL_Planar4 storage;
    PAL_VgaPaletteState palette;
    unsigned attempted,active,startup_stage;
    rg_u8 mode0; /* verified GC5 baseline; restore after each transaction */
} PAL_VgaPlanarHardware;

/* Initialize caller-owned state before first use. Never reinitialize
 * an open backend; shut it down via rg_hw_close first. */
void pal_vga_planar_setup(PAL_VgaPlanarHardware *,PAL_VgaPlanarPort,
                          unsigned long installed_bytes);
void pal_vga_planar_make_hardware(PAL_VgaPlanarHardware *,RG_Hardware *);
#endif
