#ifndef PAL_S3_VDD_H
#define PAL_S3_VDD_H
#include "pal_s3_session.h"
#include "pal_cursor16.h"

/* Windows 3.1 specific bridge for the supplied VDDS3764.386.
 * One resident registration per Windows boot; no linear mapping. */
const PAL_S3VddOps *pal_s3_vdd_native_ops(void);
int pal_s3_vdd_cursor_ready(void);
void pal_s3_vdd_bind_cursor(PAL_Cursor16 *);
/* Restore shadow to physical output at a safe ordinary task boundary. */
void pal_s3_vdd_sync(void);
/* Task-time trace only, with idle cursor guard held for live register reads. */
int pal_s3_vdd_trace_pending(void);
void pal_s3_vdd_trace_live(void);
#if defined(__WATCOMC__) && !defined(__386__)
#define PAL_S3_VDD_CALL __far __cdecl
#else
#define PAL_S3_VDD_CALL
#endif
/* Called only by resident assembly thunks with driver DS established. */
void PAL_S3_VDD_CALL pal_s3_vdd_restore_event(void);
void PAL_S3_VDD_CALL pal_s3_vdd_notify(unsigned event);
#endif
