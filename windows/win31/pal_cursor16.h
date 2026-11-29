#ifndef PAL_CURSOR16_H
#define PAL_CURSOR16_H
/* Windows 3.x CURSORSHAPE marshalling and cooperative software-cursor
 * state. Portable C89, independent of Win16 selector and port I/O.
 * MoveCursor publishes coordinates into an interrupt-safe Win16 mailbox;
 * CheckCursor consumes them only while the compositor is idle. The native
 * DDK critical sequence still needs runtime validation in 86Box.
 */
#include "rg_cursor.h"
#define PAL_CURSOR16_HEADER 12u
#define PAL_CURSOR16_MAX_WIRE (PAL_CURSOR16_HEADER + 256u)
/* Three 16-bit WORDs: publication flag, X and Y. On the Win16 platform
 * the DDK EnterCrit/LeaveCrit-equivalent assembly updates/consumes the
 * complete tuple in one interrupt-masked transaction. Host builds use the
 * same wire structure but ordinary C operations. */
typedef struct PAL_Move16 {
    volatile unsigned ready;
    volatile short x, y;
} PAL_Move16;
typedef struct PAL_Cursor16 {
    RG_Cursor image;
    RG_Device *screen;
    PAL_Move16 incoming, snapshot;
    /* Opt-in 386 latest-position mailbox. Only set before activation. */
    unsigned mailbox386;
    volatile unsigned composing;
    int x, y;
    volatile unsigned draw_depth;
    unsigned wants_shape;
    /* Saturating counts; read at ordinary task-time shutdown only.
     * Counts are per bind/session, not individual framebuffer writes. */
    unsigned hide_shape, hide_full, hide_overlap, hide_move, shows;
    unsigned shape_reuse, transparent_skip;
    /* GDI's paired scanline hints: defer only redisplay after actual
     * overlap, not the draw guard or mailbox across DDI calls. */
    volatile unsigned scan_active, scan_hidden;
    unsigned scan_batches, scan_deferrals;
} PAL_Cursor16;

/* Wire header is six little-endian signed WORDs, masks are two consecutive
 * arrays of height*csWidthBytes, 4 bytes per row. Negative hotspots legal. */
unsigned pal_cursor16_wire_size(const rg_u8 *header, unsigned available);
int pal_cursor16_set(PAL_Cursor16 *, const rg_u8 *, unsigned);
void pal_cursor16_bind(PAL_Cursor16 *, RG_Device *);
void pal_cursor16_unbind(PAL_Cursor16 *);
void pal_cursor16_post_move(PAL_Cursor16 *, short, short);
void pal_cursor16_check(PAL_Cursor16 *);
void pal_cursor16_begin_draw(PAL_Cursor16 *);
/* Begin a guarded transaction without automatically removing the cursor.
 * Exclude every screen source/destination rectangle before touching VRAM.
 * End with the ordinary end_draw; full begin_draw is still conservative. */
void pal_cursor16_hold(PAL_Cursor16 *);
/* Nonblocking claim for foreground recovery only, transferring idle
 * compositor ownership to draw_depth=1. Caller releases that depth. */
int pal_cursor16_try_hold_idle(PAL_Cursor16 *);
void pal_cursor16_exclude_rect(PAL_Cursor16 *,int,int,int,int);
void pal_cursor16_end_draw(PAL_Cursor16 *);
void pal_cursor16_scan_begin(PAL_Cursor16 *);
void pal_cursor16_scan_end(PAL_Cursor16 *);
#endif
