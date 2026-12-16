/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_mem_probe.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

typedef struct Mock {
    rg_u8 *raw,*linear;
    unsigned long pages,handle;
} Mock;
static Mock blocks[2];
static unsigned calls,info_calls,free_calls,fail_alloc,bad_info,bad_zero,bad_address,fail_free,alias_handle;
static PAL_MemProbe state;

unsigned long PAL_LIFE_CALL pal_mem_native_allocate(void *c,unsigned long pages,rg_u8 **addr)
{
    Mock *m;
    (void)c;
    assert(calls<2 && pages==(calls==0?64UL:256UL));
    m=&blocks[calls++];
    if(calls==fail_alloc) return 0;
    if(calls==2 && alias_handle) { *addr=blocks[0].linear; return blocks[0].handle; }
    m->raw=malloc((size_t)pages*4096u+4095u);
    assert(m->raw);
    m->linear=(rg_u8 *)(((unsigned long)m->raw+4095UL)&~4095UL);
    m->pages=pages; m->handle=0x1111UL+calls;
    memset(m->linear,0,(size_t)pages*4096u);
    if(calls==bad_zero) m->linear[65539]=1;
    *addr=calls==bad_address?0:m->linear;
    return m->handle;
}
static Mock *lookup(unsigned long handle)
{
    unsigned i;
    for(i=0;i<2;++i) if(blocks[i].handle && blocks[i].handle==handle) return &blocks[i];
    abort(); return 0;
}
unsigned long PAL_LIFE_CALL pal_mem_native_info(void *c,unsigned long handle,rg_u8 **addr)
{
    Mock *m=lookup(handle);
    (void)c; ++info_calls; *addr=m->linear;
    return m->pages+(info_calls==bad_info?1:0);
}
int PAL_LIFE_CALL pal_mem_native_free(void *c,unsigned long handle)
{
    Mock *m=lookup(handle);
    (void)c; ++free_calls;
    if(fail_free) return 0;
    free(m->raw); memset(m,0,sizeof(*m)); return 1;
}
static void setup(void)
{
    assert(!blocks[0].raw && !blocks[1].raw);
    memset(&state,0,sizeof(state));
    calls=info_calls=free_calls=fail_alloc=bad_info=bad_zero=bad_address=fail_free=alias_handle=0;
    assert(pal_mem_control(&state,0,0,0)==PAL_Q_OK);
    assert(pal_mem_control(&state,1,0,0)==PAL_Q_INSTALL);
    assert(pal_mem_control(&state,1,0,0)==PAL_Q_OK);
    assert(!calls);
}
static void run(void)
{
    assert(pal_mem_control(&state,2,0,0)==PAL_Q_OK);
    assert(pal_mem_control(&state,2,0,0)==PAL_Q_OK);
    assert(state.runs==1);
}
static void check_query(void)
{
    PAL_QueryFrame f,old;
    unsigned i;
    unsigned long expect[5][3]={{PAL_M_PASS,PAL_M_ALL,1},{2,2,0},{64,256,0},{0,0,0},{0,20,0}};
    for(i=0;i<PAL_M_BANKS;++i) {
        memset(&f,0,sizeof(f));
        f.eax=0x12340000UL|PAL_M_AX; f.ebx=PAL_M_BX;
        f.ecx=PAL_M_CX; f.edx=PAL_M_DX; f.esi=PAL_M_VERSION; f.edi=PAL_M_BANK+i;
        f.ebp=0xfeedbeefUL;
        old=f; f.esi^=1UL;
        assert(!pal_mem_reply(&state,0,&f));
        old.esi^=1UL; assert(!memcmp(&f,&old,sizeof(f))); f.esi^=1UL;
        assert(pal_mem_reply(&state,0,&f));
        assert(f.eax==(0x12340000UL|PAL_M_REPLY) && f.ebx==PAL_M_VERSION && f.ecx==i);
        assert(f.edx==expect[i][0] && f.esi==expect[i][1] && f.edi==expect[i][2]);
        assert(f.ebp==0xfeedbeefUL);
    }
}
int main(void)
{
    setup();
    assert(pal_mem_control(&state,9,0,0)==PAL_Q_OK && !calls);
    run();
    assert(state.status==PAL_M_PASS && state.checks==PAL_M_ALL && state.verified==PAL_M_BYTES);
    assert(calls==2 && info_calls==2 && free_calls==2 && !state.pending);
    check_query();
    puts("PASS: one-shot full private store probe, independent VMM size and 1310720 verified bytes, read-only banks");

    setup(); fail_alloc=2; run();
    assert(state.error==PAL_M_ALLOC && state.failed_block==2 && state.freed==1 && !state.pending);
    setup(); bad_info=2; run();
    assert(state.error==PAL_M_SIZE && state.freed==2 && !state.pending && !state.verified);
    setup(); bad_address=1; run();
    assert(state.error==PAL_M_SIZE && state.acquired==1 && state.freed==1);
    setup(); bad_zero=2; run();
    assert(state.error==PAL_M_NOT_ZERO && state.failed_offset==65539UL && state.freed==2);
    puts("PASS: failed allocation, wrong VMM size/address and nonzero fresh page are not PASS; acquired leases retired");

    setup(); fail_free=1; run();
    assert(state.error==PAL_M_FREE && state.status==PAL_M_FAIL && state.pending==2 && free_calls==2);
    assert(pal_mem_control(&state,6,0,0)==PAL_Q_OK && free_calls==2);
    fail_free=0;
    assert(pal_mem_control(&state,5,0,0)==PAL_Q_OK);
    assert(state.pending==0 && state.freed==2 && state.status==PAL_M_FAIL);
    puts("PASS: failed release remains quarantined and retries only on noncritical exit");

    setup(); alias_handle=1; run();
    assert(state.error==PAL_M_ALIAS && state.status==PAL_M_FAIL && state.pending==2 && !free_calls);
    assert(pal_mem_control(&state,5,0,0)==PAL_Q_OK && !free_calls);
    /* Mock provider deliberately violated its contract: test harness owns repair. */
    free(blocks[0].raw); memset(blocks,0,sizeof(blocks));
    puts("PASS: duplicate native handles fail closed without ambiguous double free");
    return 0;
}
