/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_grab_read.h"
#include <string.h>

#ifdef __WATCOMC__
#define PM_FAR __far
#define PM_CALL __far __cdecl
typedef char packet_size_check[(sizeof(PAL_GrabRegs)==24)?1:-1];
#else
#define PM_FAR
#define PM_CALL
#endif

#define TEST_VM 0x87654321UL
#define TEST_GEN 0x1234abcdUL
#define TEST_TICKET 0x9876fedcUL
static PAL_GrabReader reader;
static const PAL_VddTextFrame *source;
static unsigned calls;
unsigned PM_CALL pal_grab_loop(PAL_GrabRegs PM_FAR *,unsigned long);
static unsigned long lab_entry;

unsigned PM_CALL pal_grab_simulate(PAL_GrabRegs PM_FAR *a)
{
    unsigned long words[6];
    unsigned pos,i;
    const unsigned char *bytes;
    ++calls;
    if(!source || a->di) return 0;
    if(a->ax==PAL_PM_GRAB_QUERY && a->si==PAL_GRAB_IDENTIFY) {
        if(a->bx || a->cx || a->dx) return 0;
        a->ax=PAL_PM_GRAB_REPLY; a->bx=PAL_GRAB_PROVIDER;
        a->cx=PAL_GRAB_REVISION; a->dx=PAL_GRAB_BLOCK;
        a->si=PAL_GRAB_BYTES; a->di=PAL_GRAB_MAP_BITS;
        return 1;
    }
    if(a->bx!=TEST_VM) return 0;
    if(a->ax==PAL_PM_GRAB_QUERY && !a->si && (!a->dx || a->dx==TEST_TICKET) && a->cx<=1) {
        a->si=PAL_GRAB_BYTES|(a->cx?PAL_GRAB_LITERAL:0);
        a->ax=PAL_PM_GRAB_REPLY; a->cx=TEST_GEN; a->dx=TEST_TICKET;
        return 1;
    }
    if(a->ax!=PAL_PM_GRAB_READ || a->cx!=TEST_GEN || a->dx!=TEST_TICKET ||
       a->si>=PAL_GRAB_BYTES || a->si%PAL_GRAB_BLOCK) return 0;
    pos=(unsigned)a->si;
    bytes=(const unsigned char *)source;
    memset(words,0,sizeof(words));
    for(i=0;i<PAL_GRAB_BLOCK && pos+i<PAL_GRAB_BYTES;++i)
        words[i/4]|=(unsigned long)bytes[pos+i]<<(8*(i%4));
    a->ax=words[0]; a->bx=words[1]; a->cx=words[2];
    a->dx=words[3]; a->si=words[4]; a->di=words[5];
    return 1;
}

static int exchange(void *cookie,PAL_GrabRegs *packet)
{
    if(cookie!=&reader) return 0;
    if(lab_entry) ++calls;
    return pal_grab_loop(packet,lab_entry)==1;
}

/* Return the actual received frame only after all checks succeed. */
const PAL_VddTextFrame *pal_grab_roundtrip(const PAL_VddTextFrame *input,unsigned *stage)
{
    const PAL_GrabImage *image;
    PAL_GrabRegs denied,before;
    lab_entry=0; source=input; calls=0;
    *stage=1;
    memset(&denied,0xa5,sizeof(denied));
    before=denied;
    if(pal_grab_loop(&denied,0) || calls!=1 || memcmp(&denied,&before,sizeof(before))) goto fail;
    *stage=2;
    if(!pal_grab_connect(&reader,exchange,&reader) || calls!=2) goto fail;
    *stage=3;
    if(!pal_grab_read(&reader,exchange,&reader,TEST_VM,TEST_GEN,0) || calls!=375) goto fail;
    *stage=4;
    image=pal_grab_current(&reader);
    if(!image || image->ticket!=TEST_TICKET || image->generation!=TEST_GEN ||
       image->vm!=TEST_VM || memcmp(&image->frame,input,sizeof(*input))) goto fail;
    *stage=5;
    if(!pal_grab_read(&reader,exchange,&reader,TEST_VM,TEST_GEN,0) ||
       calls!=376 || pal_grab_current(&reader)!=image) goto fail;
    source=0;
    *stage=0;
    return &image->frame;
fail:
    source=0;
    return 0;
}

/* Connect to the dedicated provider before exercising its refusal path.
 * Do not substitute the ordinary 000A VDD or the paint structure entry. */
const PAL_VddTextFrame *pal_grab_remote(const PAL_VddTextFrame *input,
                                        unsigned long entry,unsigned *stage)
{
    PAL_GrabRegs bad,before;
    const PAL_GrabImage *image;
    *stage=6;
    if(!(entry>>16)) return 0;
    lab_entry=entry; calls=0;
    if(!pal_grab_connect(&reader,exchange,&reader) || calls!=1) goto failed;
    *stage=7;
    bad.ax=PAL_PM_GRAB_READ; bad.bx=TEST_VM; bad.cx=TEST_GEN;
    bad.dx=TEST_TICKET; bad.si=PAL_GRAB_BYTES; bad.di=0;
    before=bad;
    if(exchange(&reader,&bad) || calls!=2 || memcmp(&bad,&before,sizeof(bad))) goto failed;
    *stage=8;
    if(!pal_grab_read(&reader,exchange,&reader,TEST_VM,TEST_GEN,0) || calls!=375) goto failed;
    *stage=9;
    image=pal_grab_current(&reader);
    if(!image || image->ticket!=TEST_TICKET || image->generation!=TEST_GEN ||
       image->vm!=TEST_VM || memcmp(&image->frame,input,sizeof(*input))) goto failed;
    *stage=10;
    if(!pal_grab_read(&reader,exchange,&reader,TEST_VM,TEST_GEN,0) ||
       calls!=376 || pal_grab_current(&reader)!=image) goto failed;
    lab_entry=0;
    *stage=0;
    return &image->frame;
failed:
    lab_entry=0;
    return 0;
}

#include "pal_live.h"
/* Only a peer that passed the full DOS exchange is eligible for a probe.
 * Never retain a pointer to the reader's slots in the display window. */
static unsigned long dos_peer,dos_ticket;

unsigned long pal_grab_dos_ticket(unsigned long entry)
{
    PAL_GrabRegs a;
    if(!entry || entry!=dos_peer || lab_entry || reader.busy) return 0;
    a.ax=PAL_PM_GRAB_QUERY; a.bx=a.cx=a.dx=a.di=0; a.si=3;
    if(pal_grab_loop(&a,entry)!=1 || a.ax!=PAL_PM_GRAB_REPLY ||
       a.bx!=0x444f5331UL || a.cx!=1 || a.si!=PAL_GRAB_BYTES || a.di) return 0;
    return a.dx;
}

unsigned long pal_grab_dos_verified(void)
{
    return dos_ticket;
}

const PAL_VddTextFrame *pal_grab_receive(unsigned long entry,unsigned long expected,
                                     unsigned *seq,
                                     unsigned *stage)
{
    PAL_GrabRegs a;
    const PAL_GrabImage *image;
    *stage=11;
    if(!(entry>>16)) return 0;
    lab_entry=entry; calls=0;
    if(!pal_grab_connect(&reader,exchange,&reader)) goto failed;
    *stage=12;
    a.ax=PAL_PM_GRAB_QUERY; a.bx=a.cx=a.dx=a.di=0; a.si=3;
    if(!exchange(&reader,&a) || a.ax!=PAL_PM_GRAB_REPLY || a.bx!=0x444f5331UL ||
       a.cx!=1 || !a.dx || a.si!=PAL_GRAB_BYTES || a.di) goto failed;
    *stage=13;
    if(!pal_grab_read(&reader,exchange,&reader,a.bx,a.cx,0)) goto failed;
    *stage=14;
    image=pal_grab_current(&reader);
    if(!image || image->ticket!=a.dx) goto failed;
    if(seq) {
        *seq=pal_live_verify(&image->frame,expected);
        if(!*seq) goto failed;
    } else if(pal_frame_check(&image->frame)!=expected) goto failed;
    dos_peer=entry;
    dos_ticket=a.dx;
    lab_entry=0;
    *stage=0;
    return &image->frame;
failed:
    lab_entry=0;
    return 0;
}

const PAL_VddTextFrame *pal_grab_dos(unsigned long entry,unsigned long expected,
                                     unsigned *stage)
{
    return pal_grab_receive(entry,expected,0,stage);
}
