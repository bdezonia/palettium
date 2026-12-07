#ifndef PAL_S3_SESSION_H
#define PAL_S3_SESSION_H
#include "s3trio.h"
#include "pal_screen_host.h"

/* One hardware session; separate authorization for the unvalidated
 * Enhanced startup experiment. No switch handling or engine there yet. */
#define PAL_S3_TRIAL_KEY 7641u
#define PAL_S3_ENH_KEY 7642u
#define PAL_S3_TRIAL_KIB 4096u
typedef enum PAL_S3Route {
    PAL_S3_BLOCKED=0, PAL_S3_STANDARD, PAL_S3_ENH_STARTUP
} PAL_S3Route;
typedef struct PAL_S3Profile {
    unsigned long flags;
    unsigned kib,key,accel,enh_key;
    char vdd[32],grabber[32];
} PAL_S3Profile;
typedef struct PAL_S3Session {
    S3TrioState card;
    RG_Hardware hardware;
    PAL_ScreenHost host;
} PAL_S3Session;

PAL_S3Route pal_s3_profile_route(const PAL_S3Profile *);
int pal_s3_candidate(PAL_GDIINFO *,const PAL_S3Profile *);
int pal_s3_session_start(PAL_S3Session *,S3TrioPort,const PAL_S3Profile *,
                         unsigned vdd_selector,PAL_U32);
void pal_s3_session_report(const PAL_S3Session *);
#endif
