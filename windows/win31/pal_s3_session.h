#ifndef PAL_S3_SESSION_H
#define PAL_S3_SESSION_H
#include "s3trio.h"
#include "pal_screen_host.h"

/* First Windows experiment: the exact original Trio64 4 MiB DOS
 * reference, Standard mode only. Optional synchronous 2D engine;
 * no Enhanced VDD authorization. */
#define PAL_S3_TRIAL_KEY 7641u
#define PAL_S3_TRIAL_KIB 4096u
typedef struct PAL_S3Session {
    S3TrioState card;
    RG_Hardware hardware;
    PAL_ScreenHost host;
} PAL_S3Session;

int pal_s3_trial_permitted(unsigned long flags,unsigned kib,unsigned key);
int pal_s3_candidate(PAL_GDIINFO *,unsigned long,unsigned,unsigned);
int pal_s3_session_start(PAL_S3Session *,S3TrioPort,unsigned long,
                         unsigned,unsigned,unsigned,PAL_U32);
void pal_s3_session_report(const PAL_S3Session *);
#endif
