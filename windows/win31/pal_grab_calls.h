/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PAL_GRAB_CALLS_H
#define PAL_GRAB_CALLS_H
#include "pal_grab_gdi.h"
#include "pal_grab_prefix.h"

/* Viewer-owned context only. Never cast a Windows EXTPAINTSTRUC to this.
 * The last six argument bytes are opaque Win16 stack slots. */
typedef struct PAL_GrabView {
    unsigned char prefix[PAL_EP_BYTES];
    unsigned long vm;
    unsigned height_rows;
    const PAL_VddTextFrame *frame;
    PAL_GrabBand *work;
    unsigned shown,wanted;
    int phase,wanted_phase,rows,busy;
} PAL_GrabView;
typedef void FAR *PAL_GrabContext;
void pal_grab_bind(PAL_GrabView *);
WORD FAR PASCAL __export PaintScreen(PAL_GrabContext);
WORD FAR PASCAL __export UpdateScreen(PAL_GrabContext,WORD,WORD,WORD);
WORD FAR PASCAL __export GetDisplayUpd(PAL_GrabContext,WORD,WORD,WORD);
#endif
