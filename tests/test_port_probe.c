/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_port_probe.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned installs,locals;
static int allow;
static unsigned long local_handle;
int pal_port_native_install(void) { ++installs; return allow; }
void pal_port_native_local(unsigned long h) { ++locals; local_handle=h; }
static void signature(PAL_QueryFrame *f)
{
    memset(f,0,sizeof(*f));
    f->eax=0x12340000UL|PAL_P_AX; f->ebx=0x56780000UL|PAL_P_BX;
    f->ecx=0x9abc0000UL|PAL_P_CX; f->edx=0xdef00000UL|PAL_P_DX;
    f->esi=0x11110000UL|PAL_P_VERSION; f->edi=0x22220000UL|PAL_P_DI;
    f->ebp=0x2468; f->reserved=0x1357;
}
static void check(PAL_PortProbe *p,unsigned long h,unsigned flags,
                  unsigned gen,unsigned reads,unsigned errors)
{
    PAL_QueryFrame f,old;
    signature(&f); old=f; ++f.edi;
    assert(!pal_port_reply(p,h,&f));
    --f.edi; assert(!memcmp(&f,&old,sizeof(f)));
    assert(pal_port_reply(p,h,&f));
    assert(f.eax==(0x12340000UL|PAL_P_REPLY) && f.ebx==(0x56780000UL|PAL_P_VERSION));
    if((f.ecx&0xffffUL)!=flags || (f.edx&0xffffUL)!=gen || (f.esi&0xffffUL)!=reads || (f.edi&0xffffUL)!=errors) fprintf(stderr,"handle %lu actual %lu,%lu,%lu,%lu expected %u,%u,%u,%u\n",h,f.ecx&65535UL,f.edx&65535UL,f.esi&65535UL,f.edi&65535UL,flags,gen,reads,errors);
    assert(f.ecx==(0x9abc0000UL|flags) && f.edx==(0xdef00000UL|gen) &&
           f.esi==(0x11110000UL|reads) && f.edi==(0x22220000UL|errors));
    assert(f.ebp==old.ebp && f.reserved==old.reserved);
}
static void create(PAL_PortProbe *p,unsigned long h)
{
    assert(pal_port_control(p,PAL_VM_CREATE,h,0)==PAL_Q_OK);
    assert(pal_port_control(p,PAL_VM_CRITICAL_INIT,h,0)==PAL_Q_OK);
    assert(pal_port_control(p,PAL_VM_INIT,h,0)==PAL_Q_OK);
}
int main(void)
{
    PAL_PortProbe p;
    unsigned long i;
    memset(&p,0,sizeof(p));
    assert(pal_port_control(&p,PAL_VM_DEVICE_INIT,1,2)==PAL_Q_FAIL && !installs);
    allow=0;
    assert(pal_port_control(&p,PAL_VM_DEVICE_INIT,1,1)==PAL_Q_INSTALL);
    assert(installs==1 && pal_port_control(&p,PAL_VM_DEVICE_INIT,1,1)==PAL_Q_OK);
    create(&p,2); assert(!locals);
    check(&p,2,PAL_P_SYSTEM|PAL_P_READY,1,0,0);
    memset(&p,0,sizeof(p)); allow=1;
    assert(pal_port_control(&p,PAL_VM_DEVICE_INIT,1,1)==PAL_Q_INSTALL && installs==2);
    create(&p,2); create(&p,3);
    assert(locals==2 && local_handle==3);
    check(&p,2,PAL_P_OK,1,0,0); check(&p,3,PAL_P_OK,2,0,0);
    check(&p,1,PAL_P_SYSTEM|PAL_P_INSTALLED,0,0,0);
    for(i=1;i<=4u;++i) {
        assert(pal_port_event(&p,0xa1b2c300UL,2,0,PAL_P_PORT)==
               (0xa1b2c300UL|PAL_P_VALUE(1UL,i)));
        assert(pal_port_event(&p,0x12345600UL,3,0,PAL_P_PORT)==
               (0x12345600UL|PAL_P_VALUE(2UL,i)));
    }
    check(&p,2,PAL_P_OK,1,4,0); check(&p,3,PAL_P_OK,2,4,0);
    assert(pal_port_control(&p,PAL_VM_NOT_EXECUTABLE,2,0)==PAL_Q_OK);
    check(&p,2,PAL_P_SYSTEM|PAL_P_INSTALLED,1,4,0);
    assert(pal_port_control(&p,PAL_VM_DESTROY,2,0)==PAL_Q_OK);
    create(&p,2); assert(locals==3 && local_handle==2);
    check(&p,2,PAL_P_OK,3,0,0); check(&p,3,PAL_P_OK,2,4,0);
    assert(pal_port_event(&p,0,2,4,PAL_P_PORT)==0xffffffffUL);
    check(&p,2,PAL_P_OK|PAL_P_FAULT,3,0,1);
    puts("PASS: isolated native port policy: one-shot install/refusal, exact VM-local enable, byte IN, independent/recycled guests and invalid callback quarantine");
    memset(&p,0,sizeof(p)); allow=1;
    assert(pal_port_control(&p,PAL_VM_DEVICE_INIT,1,1)==PAL_Q_INSTALL);
    create(&p,2); create(&p,3); create(&p,4);
    check(&p,4,PAL_P_SYSTEM|PAL_P_INSTALLED|PAL_P_FAULT,0,0,2);
    assert(pal_port_control(&p,PAL_VM_SYSTEM_EXIT,1,0)==PAL_Q_OK);
    assert(pal_port_event(&p,0,2,0,PAL_P_PORT)==0xffffffffUL);
    assert(pal_port_control(&p,PAL_VM_SYS_CRITICAL_EXIT,1,0)==PAL_Q_OK);
    puts("PASS: diagnostic capacity and shutdown fail closed without blocking VM creation");
    return 0;
}
