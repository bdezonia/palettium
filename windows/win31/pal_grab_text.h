/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PAL_GRAB_TEXT_H
#define PAL_GRAB_TEXT_H
/* Page zero of the qualified firmware 80x25 color text mode. All fields
 * are bytes, including the paired character/attribute stream. */
typedef struct PAL_VddTextFrame {
    unsigned char cells[4000],glyph[256][16],dac[256][3],palette[16];
    unsigned char cursor[4],hidden,pel_mask;
    unsigned char mode,select_color,planes;
} PAL_VddTextFrame;

/* Normalized 640x400, packed high nibble first. Top-origin scanline.
 * Supply independent blink phases. Output palette is 16 BGR0 entries. */
int pal_grab_line(const PAL_VddTextFrame *,unsigned y,int blink_on,int cursor_on,
                  unsigned char *dst,unsigned capacity);
int pal_grab_colors(const PAL_VddTextFrame *,unsigned char *dst,unsigned capacity);
#endif
