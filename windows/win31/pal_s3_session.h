#ifndef PAL_S3_SESSION_H
#define PAL_S3_SESSION_H
#include "s3trio.h"
#include "pal_screen_host.h"

/* One hardware session; exact OEM Enhanced profile and explicit opt-in
 * engine selection. Software Enhanced switching validated at v0195. */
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
struct PAL_S3Session;
/* Private VDD service lifecycle, injected only for the Enhanced route.
 * begin must be transactional; once it succeeds end is always called. */
typedef struct PAL_S3VddOps {
    int (*begin)(struct PAL_S3Session *);
    int (*register_screen)(struct PAL_S3Session *);
    int (*capture)(void);
    void (*end)(void);
    int (*capture_engine)(void); /* after startup engine smoke, if requested */
} PAL_S3VddOps;
typedef struct PAL_S3Session {
    S3TrioState card;
    RG_Hardware hardware;
    PAL_ScreenHost host;
    const PAL_S3VddOps *vdd;
} PAL_S3Session;

PAL_S3Route pal_s3_profile_route(const PAL_S3Profile *);
int pal_s3_candidate(PAL_GDIINFO *,const PAL_S3Profile *);
int pal_s3_session_start(PAL_S3Session *,S3TrioPort,const PAL_S3Profile *,
                         const PAL_S3VddOps *,PAL_U32);
void pal_s3_session_stop(PAL_S3Session *);
int pal_s3_session_resume(PAL_S3Session *);
int pal_s3_session_replay_palette(PAL_S3Session *);
void pal_s3_session_report(const PAL_S3Session *);
void pal_s3_session_report_layout(PAL_S3Session *);
#endif
