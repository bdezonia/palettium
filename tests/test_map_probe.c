/* SPDX-License-Identifier: Apache-2.0 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pal_map_probe.h"

#define SYS 1UL
#define A 2UL
#define B 3UL
#define SLOT 0x22000UL
#define NUL 8UL
#define NUL_PTE 0x101007UL
static unsigned long area=SLOT, mapping[4], alloc_count,free_count,reserves,maps;
static unsigned long fail_map_vm, fail_null_vm, bad_pte_vm, fail_free, bad_info;
static unsigned long fail_alloc;
static unsigned char raw[2][8192];
static rg_u8 *page[2];
static unsigned live[2];
static PAL_MapProbe p;
static unsigned long frame(unsigned long block)
{
    return block==NUL?NUL_PTE:0x200007UL+(block-10UL)*4096UL;
}
unsigned long pal_map_native_reserve(void) { ++reserves; return area; }
unsigned long pal_map_native_nul(void) { return NUL; }
int pal_map_native_map(unsigned long block,unsigned long vm,unsigned long pg)
{
    assert(vm>=1 && vm<=3 && pg==SLOT/4096UL);
    assert(block==NUL || (block>=10 && block<=11 && live[block-10]));
    ++maps;
    if((block==NUL && vm==fail_null_vm) || (block!=NUL && vm==fail_map_vm)) return 0;
    mapping[vm]=block;
    return 1;
}
int pal_map_native_pte(unsigned long vm,unsigned long addr,unsigned long *out)
{
    unsigned i;
    if(vm) {
        assert(addr==SLOT && vm<=3 && mapping[vm]);
        *out=frame(mapping[vm]);
        if(vm==bad_pte_vm && mapping[vm]!=NUL) *out=NUL_PTE;
    } else {
        for(i=0;i<2;++i)
            if(live[i] && addr==(unsigned long)page[i]) { *out=frame(10+i); return 1; }
        assert(0);
    }
    return 1;
}
unsigned long pal_mem_native_allocate(void *cookie,unsigned long pages,rg_u8 **linear)
{
    unsigned i;
    assert(!cookie && pages==1);
    if(fail_alloc) return 0;
    for(i=0;i<2;++i) if(!live[i]) {
        ++alloc_count; live[i]=1;
        *linear=page[i]; memset(page[i],0,4096); return 10+i;
    }
    assert(0); return 0;
}
unsigned long pal_mem_native_info(void *cookie,unsigned long block,rg_u8 **linear)
{
    assert(!cookie && block>=10 && block<=11);
    *linear=page[block-10]; return bad_info?0:1;
}
int pal_mem_native_free(void *cookie,unsigned long block)
{
    unsigned i;
    assert(!cookie && block>=10 && block<=11 && live[block-10]);
    for(i=1;i<=3;++i) assert(mapping[i]!=block);
    if(fail_free) return 0;
    ++free_count; live[block-10]=0; return 1;
}
static void reset(void)
{
    unsigned i;
    memset(&p,0,sizeof(p)); memset(mapping,0,sizeof(mapping)); memset(live,0,sizeof(live));
    area=SLOT; free_count=alloc_count=reserves=maps=0;
    fail_map_vm=fail_null_vm=bad_pte_vm=fail_free=bad_info=fail_alloc=0;
    for(i=0;i<2;++i) page[i]=(rg_u8 *)(((unsigned long)raw[i]+4095UL)&~4095UL);
}
static int event(unsigned long msg,unsigned long vm)
{
    return pal_map_control(&p,msg,vm,msg==PAL_VM_DEVICE_INIT?SYS:0);
}
static PAL_QueryFrame query(unsigned long vm)
{
    PAL_QueryFrame f;
    memset(&f,0,sizeof(f)); f.eax=PAL_M_AX; f.ebx=PAL_M_BX;
    f.ecx=PAL_M_CX; f.edx=PAL_M_DX; f.esi=PAL_M_VERSION; f.edi=PAL_M_DI;
    assert(pal_map_reply(&p,vm,&f));
    assert(f.eax==PAL_M_REPLY && f.ebx==PAL_M_VERSION);
    return f;
}
static void start(void)
{
    assert(event(PAL_VM_DEVICE_INIT,SYS)==PAL_Q_INSTALL);
    assert(event(PAL_VM_DEVICE_INIT,SYS)==PAL_Q_OK);
    assert(reserves==1 && maps==0);
    event(PAL_VM_INIT_COMPLETE,SYS); assert(maps==0);
    event(PAL_VM_SYS_VM_INIT,SYS); assert(mapping[SYS]==NUL && p.system_ok);
}
static void create(unsigned long vm)
{
    event(PAL_VM_CREATE,vm);
    assert(!(query(vm).ecx&PAL_M_LIVE));
    event(PAL_VM_INIT,vm);
}
static void check(unsigned long vm,unsigned long gen,unsigned retired)
{
    PAL_QueryFrame f=query(vm);
    unsigned i;
    assert(f.ecx==PAL_M_OK && f.edx==gen && f.esi==SLOT/16 && f.edi==retired);
    for(i=0;i<4096;++i) assert(page[mapping[vm]-10][i]==PAL_M_VALUE(gen,i));
}
int main(void)
{
    PAL_QueryFrame f;
    reset(); start(); create(A); create(B); check(A,1,0); check(B,2,0);
    assert(mapping[A]!=mapping[B] && alloc_count==2 && mapping[SYS]==NUL);
    event(PAL_VM_TERMINATE,A); assert(!(query(A).ecx&PAL_M_LIVE) && mapping[A]!=NUL);
    event(PAL_VM_NOT_EXECUTABLE,A); assert(mapping[A]==NUL && p.revoked==1 && free_count==0);
    event(PAL_VM_NOT_EXECUTABLE,A); assert(p.revoked==1);
    event(PAL_VM_DESTROY,A); check(B,2,0x101); assert(free_count==1);
    create(A); check(A,3,0x101); check(B,2,0x101);
    event(PAL_VM_NOT_EXECUTABLE,B); event(PAL_VM_DESTROY,B); check(A,3,0x202);
    puts("PASS: native map policy: startup reservation before map, same V86 address distinct backings, verified NUL revoke then free, exact generation reuse");
    reset(); area=0xa0000; event(PAL_VM_DEVICE_INIT,SYS); event(PAL_VM_SYS_VM_INIT,SYS);
    create(A); f=query(A); assert(f.ecx==PAL_M_FAULT && !f.esi && maps==0 && !alloc_count);
    reset(); start(); fail_map_vm=A; create(A);
    assert(query(A).ecx==(PAL_M_RESERVED|PAL_M_SYSTEM_NUL|PAL_M_FAULT));
    event(PAL_VM_NOT_EXECUTABLE,A); event(PAL_VM_DESTROY,A);
    assert(free_count==1 && p.revoked==1);
    reset(); start(); bad_pte_vm=A; create(A); assert(query(A).ecx& PAL_M_FAULT);
    event(PAL_VM_NOT_EXECUTABLE,A); event(PAL_VM_DESTROY,A); assert(free_count==1);
    reset(); start(); create(A); fail_null_vm=A; event(PAL_VM_NOT_EXECUTABLE,A);
    event(PAL_VM_DESTROY,A); assert(!free_count && p.fault && mapping[A]!=NUL);
    assert(!query(A).esi);
    reset(); start(); create(A); event(PAL_VM_DESTROY,A); assert(!free_count && p.fault);
    reset(); start(); create(A); event(PAL_VM_NOT_EXECUTABLE,A); fail_free=1;
    event(PAL_VM_DESTROY,A); assert(!free_count && p.fault && mapping[A]==NUL);
    reset(); start(); bad_info=1; create(A); assert(mapping[A]==NUL && p.fault);
    event(PAL_VM_NOT_EXECUTABLE,A); event(PAL_VM_DESTROY,A); assert(free_count==1);
    reset(); start(); fail_alloc=1; create(A); assert(mapping[A]==NUL && p.fault);
    event(PAL_VM_NOT_EXECUTABLE,A); event(PAL_VM_DESTROY,A); assert(free_count==0);
    reset(); start(); create(A); event(PAL_VM_SYS_CRITICAL_EXIT,SYS);
    assert(query(A).ecx&PAL_M_FAULT);
    event(PAL_VM_NOT_EXECUTABLE,A); event(PAL_VM_DESTROY,A);
    assert(!free_count && mapping[A]!=NUL);
    f=query(A); f.eax=PAL_M_AX; /* response is not a valid request */
    assert(!pal_map_reply(&p,A,&f));
    puts("PASS: wrong reserved range, map/PTE/lease/free failures and abnormal lifecycle fail closed; no release before verified revoke");
    return 0;
}
