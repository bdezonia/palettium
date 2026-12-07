#include "pal_s3_session.h"
#include "pal_display_format.h"
#include "pal_boottrace.h"

int pal_s3_trial_permitted(unsigned long flags,unsigned kib,unsigned key)
{
    return (flags&0x0031UL)==0x0011UL &&
        kib==PAL_S3_TRIAL_KIB && key==PAL_S3_TRIAL_KEY;
}
int pal_s3_candidate(PAL_GDIINFO *info,unsigned long flags,unsigned kib,unsigned key)
{
    return pal_s3_trial_permitted(flags,kib,key) &&
        pal_display_candidate(info,PAL_DISPLAY_INDEX8,640u,480u,sizeof(PAL_PDEVICE));
}
int pal_s3_session_start(PAL_S3Session *s,S3TrioPort io,unsigned long flags,
                         unsigned kib,unsigned key,PAL_U32 token)
{
    S3TrioIdentity id;
    if (!s || !token || s->host.running || s->host.binding.active ||
        !pal_s3_trial_permitted(flags,kib,key)) return 0;
    if (!s3trio_identify(&io,&id) ||
        id.reported_bytes!=(rg_offset)kib*1024UL) {
        pal_boottrace("S3 ID/CAPACITY FAIL");
        return 0;
    }
    pal_boottrace("S3 ID/CAPACITY OK");
    s3trio_setup(&s->card,io);
    s3trio_make_hardware(&s->card,&s->hardware);
    if (!pal_screen_host_start(&s->host,&s->hardware,640u,480u,token)) {
        pal_boottrace_hex("S3 STARTUP STAGE",s->card.stage);
        return 0;
    }
    if (s->card.id.reported_bytes!=id.reported_bytes) {
        pal_screen_host_stop(&s->host);
        return 0;
    }
    pal_boottrace_hex("S3 STARTUP STAGE",s->card.stage);
    pal_boottrace("S3 SOFTWARE RENDERER");
    return 1;
}
