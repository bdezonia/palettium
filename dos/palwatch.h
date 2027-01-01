/* SPDX-License-Identifier: Apache-2.0 */
/* Private to palsnap.c. Keep the resident observation path free of
 * DOS, BIOS, C library and endpoint lookup calls. The outer DOS parent
 * owns the font, palette and private API address for the child's lifetime. */
#include <process.h>
#include <stdlib.h>
#include <signal.h>

extern unsigned __far __cdecl pal_watch_start(unsigned vector);
extern unsigned __far __cdecl pal_watch_stop(void);
static unsigned long watch_entry,watch_seed;
static volatile unsigned watch_sent,watch_error,watch_samples,watch_changed;
static volatile unsigned long watch_calls;
static unsigned watch_tick;
static volatile unsigned timed_watch,hash_pos,send_pos,pending,drained;
static unsigned long running_sum;

/* INT 1Ch only. Keep snap immutable from the start of the checksum
 * until the last six-byte transaction. No disk calls or VM lookups. */
static void tick_slice(void)
{
    unsigned end,i,n;
    if(hash_pos<sizeof(snap)) {
        end=hash_pos+1024u;
        if(end>sizeof(snap)) end=sizeof(snap);
        running_sum=pal_live_part(&snap,hash_pos,end,running_sum);
        hash_pos=end;
        if(end==sizeof(snap)) pal_live_finish(&snap,running_sum);
        return;
    }
    for(n=0;n<48 && send_pos<sizeof(snap);++n) {
        i=send_pos;
        if(pal_snap_send(watch_entry,i,pair(i),pair(i+2),pair(i+4))!=0x3652u) {
            watch_error=2;
            return;
        }
        send_pos=i+6;
    }
    if(send_pos>=sizeof(snap)) {
        ++watch_sent;
        pending=0;
        watch_changed=0;
    }
}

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
    if(pending) { tick_slice(); return; }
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
    if(timed_watch) {
        pal_live_begin(&snap,watch_seed,watch_sent+1);
        send_pos=hash_pos=0;
        running_sum=1;
        pending=1;
        return;
    }
    pal_live_stamp(&snap,watch_seed,watch_sent+1);
    if(!send_frame(watch_entry)) { watch_error=2; return; }
    ++watch_sent;
    watch_changed=0;
}

/* Child workload. No DOS idle, PALPM or parent calls during the test.
 * The two output strings never coexist on the target row. */
int pal_spin(int compute)
{
    static const char *labels[]={"alpha366","bravo366","finished"};
    volatile unsigned char __far *b=MK_FP(0x40,0);
    volatile unsigned char __far *row=MK_FP(0xb800,20*160);
    volatile unsigned __far *ticks=MK_FP(0x40,0x6c);
    unsigned char saved[160];
    union REGS in,out;
    unsigned phase,i,begin,prev;
    unsigned long stalled;
    int result=0;
    if(!watch_mode(b)) return 7;
    memset(&in,0,sizeof(in));
    for(i=0;i<160;++i) saved[i]=row[i];
    for(phase=0;phase<3;++phase) {
        for(i=0;i<80;++i) {
            row[2*i]=(unsigned char)(i<8?labels[phase][i]:' ');
            row[2*i+1]=0x1f;
        }
        begin=prev=*ticks;
        stalled=0;
        while((unsigned)(*ticks-begin)<(compute?110u:48u)) {
            if(!compute) {
                in.x.ax=0x0100;
                int86(0x16,&in,&out);
            }
            if(*ticks!=prev) { prev=*ticks; stalled=0; }
            else if(++stalled>=(compute?10000000UL:200000UL)) { result=8; break; }
        }
        if(result) break;
    }
    for(i=0;i<160;++i) row[i]=saved[i];
    return result;
}

static int watch_shell(unsigned long entry,unsigned long seed,int spin)
{
    const char *shell=getenv("COMSPEC");
    FILE *out;
    int status=-1,installed=0,ok;
    if((!spin && (!shell || !*shell)) || entry!=endpoint(0x7e51) || entry==endpoint(10)) {
        puts("STOP: need COMSPEC and the same PALPM entry"); return 5;
    }
    if(spin==2) puts("TICK running - leave DOS active until DONE.");
    else if(spin) puts("BUSY running - leave DOS active until DONE.");
    else puts("WATCH child shell. Enter test commands. Type EXIT once to finish.");
    fflush(stdout);
    watch_entry=entry;
    watch_seed=seed;
    signal(SIGINT,SIG_IGN);
    timed_watch=(spin==2);
    if(pal_watch_start(timed_watch?0x1cu:spin?0x16u:0x28u)) {
        installed=1;
        if(spin) status=spawnl(P_WAIT,"A:\\PALDISP.EXE","PALDISP.EXE",timed_watch?"/COMPUTE":"/SPIN",(char *)0);
        else status=spawnl(P_WAIT,shell,shell,(char *)0);
        if(!pal_watch_stop()) {
            /* A foreign handler chained above us. Never free its target. */
            unsigned size=*(unsigned __far *)MK_FP(_psp-1,3);
            puts("STOP: interrupt vector changed. Close this DOS window now.");
            _dos_keep(6,size);
            return 6;
        }
    }
    /* Complete a frame already frozen before unhook. Do not resample
     * the post-child screen or attribute this completion to the IRQ. */
    if(pending && !watch_error) {
        drained=1;
        while(pending && !watch_error) tick_slice();
    }
    out=fopen("A:\\PALDISP.TXT","a");
    if(!out) return 4;
    if(timed_watch) ok=fprintf(out,"DOS TICK installed=%d child=%d ticks=%lu samples=%u sent=%u drained=%u error=%u restored=%d\n",
               installed,status,watch_calls,watch_samples,watch_sent,drained,watch_error,installed)>0;
    else if(spin) ok=fprintf(out,"DOS BUSY installed=%d child=%d callbacks=%lu samples=%u sent=%u error=%u restored=%d\n",
               installed,status,watch_calls,watch_samples,watch_sent,watch_error,installed)>0;
    else ok=fprintf(out,"DOS WATCH installed=%d child=%d idle=%lu samples=%u sent=%u error=%u\n",
               installed,status,watch_calls,watch_samples,watch_sent,watch_error)>0;
    if(fclose(out) || !ok) return 4;
    if(status<0 || (spin && status!=0) || watch_error || !watch_sent) {
        puts("INCOMPLETE - close PALGRAB and return PALDISP.TXT"); return 5;
    }
    if(timed_watch) puts("TICK DONE - switch to PALGRAB and close with Alt+F4.");
    else if(spin) puts("BUSY DONE - switch to PALGRAB and close with Alt+F4.");
    else puts("WATCH DONE - switch to PALGRAB and close with Alt+F4.");
    return 0;
}
