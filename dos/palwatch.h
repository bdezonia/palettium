/* SPDX-License-Identifier: Apache-2.0 */
/* Private to palsnap.c. Keep the resident observation path free of
 * DOS, BIOS, C library and endpoint lookup calls. The outer DOS parent
 * owns the font, palette and private API address for the child's lifetime. */
#include <process.h>
#include <stdlib.h>
#include <signal.h>

extern unsigned __far __cdecl pal_watch_start(void);
extern unsigned __far __cdecl pal_watch_stop(void);
static unsigned long watch_entry,watch_seed;
static volatile unsigned watch_sent,watch_error,watch_samples,watch_changed;
static volatile unsigned long watch_calls;
static unsigned watch_tick;

static int watch_mode(const volatile unsigned char __far *b)
{
    return b[0x49]==3 && b[0x4a]==80 && !b[0x4b] && !b[0x62] &&
           b[0x84]==24 && !b[0x4e] && !b[0x4f] && b[0x85]==16;
}

void __far __cdecl pal_watch_idle(void)
{
    volatile unsigned char __far *b=MK_FP(0x40,0);
    volatile unsigned char __far *v=MK_FP(0xb800,0);
    unsigned i,position,now;
    ++watch_calls;
    if(watch_error || watch_sent>=PAL_WATCH_COUNT) return;
    now=b[0x6c] | ((unsigned)b[0x6d]<<8);
    if((unsigned)(now-watch_tick)<12u) return;
    watch_tick=now;
    ++watch_samples;
    if(!watch_mode(b)) { watch_error=1; return; }
    position=b[0x51]*80u+b[0x50];
    if(b[0x51]>=25 || b[0x50]>=80) return;
    for(i=0;i<4000 && snap.cells[i]==v[i];++i) {}
    if(i==4000 && !watch_changed && snap.cursor[0]==b[0x61] &&
       snap.cursor[1]==b[0x60] && snap.cursor[2]==(position>>8) &&
       snap.cursor[3]==(unsigned char)position) return;
    watch_changed=1;
    for(i=0;i<4000;++i) snap.cells[i]=v[i];
    snap.cursor[0]=b[0x61]; snap.cursor[1]=b[0x60];
    snap.cursor[2]=(unsigned char)(position>>8);
    snap.cursor[3]=(unsigned char)position;
    for(i=0;i<4000;++i) if(snap.cells[i]!=v[i]) return;
    if(!watch_mode(b) || position!=b[0x51]*80u+b[0x50]) return;
    pal_live_stamp(&snap,watch_seed,watch_sent+1);
    if(!send_frame(watch_entry)) { watch_error=2; return; }
    ++watch_sent;
    watch_changed=0;
}

static int watch_shell(unsigned long entry,unsigned long seed)
{
    const char *shell=getenv("COMSPEC");
    FILE *out;
    int status=-1,installed=0,ok;
    if(!shell || !*shell || entry!=endpoint(0x7e51) || entry==endpoint(10)) {
        puts("STOP: need COMSPEC and the same PALPM entry"); return 5;
    }
    puts("WATCH child shell. Enter test commands. Type EXIT once to finish.");
    fflush(stdout);
    watch_entry=entry;
    watch_seed=seed;
    signal(SIGINT,SIG_IGN);
    if(pal_watch_start()) {
        installed=1;
        status=spawnl(P_WAIT,shell,shell,(char *)0);
        if(!pal_watch_stop()) {
            /* A foreign handler chained above us. Never free its target. */
            unsigned size=*(unsigned __far *)MK_FP(_psp-1,3);
            puts("STOP: INT 28h changed. Close this DOS window now.");
            _dos_keep(6,size);
            return 6;
        }
    }
    out=fopen("A:\\PALDISP.TXT","a");
    if(!out) return 4;
    ok=fprintf(out,"DOS WATCH installed=%d child=%d idle=%lu samples=%u sent=%u error=%u\n",
               installed,status,watch_calls,watch_samples,watch_sent,watch_error)>0;
    if(fclose(out) || !ok) return 4;
    if(status<0 || watch_error || !watch_sent) {
        puts("INCOMPLETE - close PALGRAB and return PALDISP.TXT"); return 5;
    }
    puts("WATCH DONE - switch to PALGRAB and close with Alt+F4.");
    return 0;
}
