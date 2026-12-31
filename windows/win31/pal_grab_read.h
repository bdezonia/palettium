/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PAL_GRAB_READ_H
#define PAL_GRAB_READ_H
#include "pal_grab_text.h"
#include "pal_grab_wire.h"

/* Adapter returns 1 only on successful dispatch with CF clear. Caller
 * supplies an already matched private endpoint, never an arbitrary 3GR slot. */
typedef struct PAL_GrabRegs {
    unsigned long ax,bx,cx,dx,si,di;
} PAL_GrabRegs;
typedef int (*PAL_GrabExchange)(void *,PAL_GrabRegs *);
typedef struct PAL_GrabImage {
    PAL_VddTextFrame frame;
    unsigned long vm,generation,ticket;
} PAL_GrabImage;
/* Zero-initialize in static storage. Serialized use. A returned image
 * remains valid until the next successful publication. */
typedef struct PAL_GrabReader {
    PAL_GrabImage image[2];
    unsigned visible,busy;
    PAL_GrabExchange endpoint;
    void *cookie;
} PAL_GrabReader;
const PAL_GrabImage *pal_grab_current(const PAL_GrabReader *);
/* Bind only an independently selected Palettium endpoint. Binding
 * invalidates all cached frames, including on failed negotiation. */
int pal_grab_connect(PAL_GrabReader *,PAL_GrabExchange,void *);
int pal_grab_read(PAL_GrabReader *,PAL_GrabExchange,void *,unsigned long vm,
                  unsigned long generation,unsigned repaint);
#endif
