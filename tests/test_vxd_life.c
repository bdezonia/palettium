/* SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <limits.h>
#include "../windows/win31/vxd/pallife.h"

#define CHECK(e) do { if(!(e)) { printf("FAIL: lifecycle %d\n",__LINE__); return 1; } } while(0)
#define STEP(m,h,q) pal_life_step(&s,(m),(h),(q))
#define BOOT() do { CHECK(STEP(1,100,100)==PAL_LIFE_OK); \
    CHECK(STEP(2,0,0)==PAL_LIFE_OK); CHECK(STEP(3,100,0)==PAL_LIFE_OK); } while(0)
#define RESET() do { s.system=s.guest=s.stage=s.guest_stage=0; } while(0)

int main(void)
{
    PAL_Life s;
    unsigned long i;
    RESET();
    CHECK(STEP(1,100,101)==PAL_LIFE_FAIL_INIT);
    CHECK(STEP(3,100,0)==PAL_LIFE_OK);
    CHECK(STEP(7,200,0)==PAL_LIFE_OK);
    CHECK(STEP(8,200,0)==PAL_LIFE_OK);
    CHECK(STEP(9,200,0)==PAL_LIFE_OK);
    RESET();
    CHECK(STEP(1,0,0)==PAL_LIFE_FAIL_INIT);
#if ULONG_MAX > 0xffffffffUL
    RESET();
    CHECK(STEP(1,ULONG_MAX,ULONG_MAX)==PAL_LIFE_FAIL_INIT);
#endif
    RESET();
    BOOT();
    CHECK(STEP(7,100,0)==PAL_LIFE_OK && s.guest==0);
    CHECK(STEP(7,0,0)==PAL_LIFE_OK && s.guest==0);
    CHECK(STEP(9,200,0)==PAL_LIFE_OK);
    CHECK(STEP(7,200,0)==PAL_LIFE_OK);
    CHECK(STEP(9,200,0)==PAL_LIFE_OK); /* not critical-init yet */
    CHECK(STEP(8,201,0)==PAL_LIFE_OK);
    CHECK(STEP(9,200,0)==PAL_LIFE_OK);
    CHECK(STEP(8,200,0)==PAL_LIFE_OK);
    CHECK(STEP(9,201,0)==PAL_LIFE_OK);
    CHECK(STEP(9,200,0)==PAL_LIFE_REPORT);
    for(i=0;i<256;++i) {
        if(i!=1) CHECK(STEP(i,200,0)==PAL_LIFE_OK);
    }
    RESET();
    BOOT();
    CHECK(STEP(7,200,0)==PAL_LIFE_OK);
    CHECK(STEP(8,200,0)==PAL_LIFE_OK);
    CHECK(STEP(11,200,0)==PAL_LIFE_OK);
    CHECK(STEP(9,200,0)==PAL_LIFE_OK);
    CHECK(STEP(12,200,0)==PAL_LIFE_OK);
    CHECK(STEP(7,200,0)==PAL_LIFE_OK);
    CHECK(STEP(9,200,0)==PAL_LIFE_OK);
    CHECK(STEP(8,200,0)==PAL_LIFE_OK);
    CHECK(STEP(9,200,0)==PAL_LIFE_REPORT);
    RESET();
    CHECK(STEP(1,100,100)==PAL_LIFE_OK);
    CHECK(STEP(3,100,0)==PAL_LIFE_OK); /* init complete missing */
    CHECK(STEP(2,0,0)==PAL_LIFE_OK);
    CHECK(STEP(7,200,0)==PAL_LIFE_OK);
    CHECK(STEP(8,200,0)==PAL_LIFE_OK);
    CHECK(STEP(9,200,0)==PAL_LIFE_OK);
    RESET();
    CHECK(STEP(1,100,100)==PAL_LIFE_OK);
    CHECK(STEP(2,0,0)==PAL_LIFE_OK);
    CHECK(STEP(3,101,0)==PAL_LIFE_OK);
    CHECK(STEP(7,200,0)==PAL_LIFE_OK);
    CHECK(STEP(8,200,0)==PAL_LIFE_OK);
    CHECK(STEP(9,200,0)==PAL_LIFE_OK);
    RESET();
    BOOT();
    CHECK(STEP(7,200,0)==PAL_LIFE_OK);
    CHECK(STEP(8,200,0)==PAL_LIFE_OK);
    CHECK(STEP(4,100,0)==PAL_LIFE_OK);
    CHECK(STEP(9,200,0)==PAL_LIFE_OK);
    CHECK(pal_life_step(0,1,100,100)==PAL_LIFE_FAIL_INIT);
    CHECK(pal_life_step(0,9,100,0)==PAL_LIFE_OK);
    puts("PASS: lifecycle diagnostic exact system and guest sequence, stale/failed cases, one-shot result");
    return 0;
}
