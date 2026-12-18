/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "pal_vdd_native_pages.h"
static unsigned fault,allocs,infos,frees;
static unsigned long h=0x1234UL;
unsigned long PAL_LIFE_CALL pal_mem_native_allocate(void *cookie,unsigned long pages,rg_u8 **out)
{
    assert(!cookie && pages==64UL);
    ++allocs; *out=(rg_u8 *)(fault==3?0x400001UL:0x400000UL);
    return fault==1?0:h;
}
unsigned long PAL_LIFE_CALL pal_mem_native_info(void *cookie,unsigned long handle,rg_u8 **out)
{
    assert(!cookie && handle==h);
    ++infos; *out=(rg_u8 *)(fault==2?0x500000UL:fault==3?0x400001UL:0x400000UL);
    return fault==4?63UL:64UL;
}
int PAL_LIFE_CALL pal_mem_native_free(void *cookie,unsigned long handle)
{
    assert(!cookie && handle==h);
    ++frees; return fault!=5;
}
int main(void)
{
    PAL_Win31PageBlock block;
    RG_VideoStoreAllocator alloc;
    RG_VideoStore store;
    unsigned i;
    unsigned char bytes[8],expected[8]={0,1,2,3,4,5,6,7};
    assert(memcpy(bytes,expected,8)==bytes && !memcmp(bytes,expected,8));
    assert(memmove(bytes+2,bytes,6)==bytes+2 && !memcmp(bytes+2,expected,6));
    assert(memmove(bytes,bytes+2,6)==bytes && !memcmp(bytes,expected,6));
    assert(memset(bytes+6,0xff,2)==bytes+6 && memcmp(bytes,expected,8)>0 &&
           memcmp(expected,bytes,8)<0);
    assert(memcpy(bytes,expected,0)==bytes && memmove(bytes,bytes,8)==bytes);
    puts("PASS: resident freestanding memory primitives, zero length, overlapping copies and unsigned comparison");
    for(i=0;i<6;++i) {
        memset(&block,0,sizeof(block)); memset(&store,0,sizeof(store));
        fault=i; allocs=infos=frees=0;
        assert(pal_win31_page_allocator(&block,&pal_win31_vdd_native_pages,&alloc));
        assert(alloc.acquire(alloc.cookie,262144UL,&store)==(i!=1));
        assert(allocs==1 && infos==(i!=1) && !frees);
        if(i==1) { assert(!block.handle); continue; }
        assert(block.handle==h && store.capacity==((i==0 || i==5)?262144UL:0));
        assert(alloc.release(alloc.cookie,&store)==(i!=5) && frees==1);
        if(i==5) {
            assert(block.handle==h && store.capacity==262144UL);
            fault=0; assert(alloc.release(alloc.cookie,&store));
        }
        assert(!block.handle && !store.capacity);
    }
    puts("PASS: selected native PG_SYS allocator validates size/address, retains malformed lease and exact free handle");
    return 0;
}
