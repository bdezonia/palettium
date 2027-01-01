/* SPDX-License-Identifier: Apache-2.0 */
/* Disposable Win16 viewer. Never load the configured grabber as a DLL. */
#include "pal_grab_calls.h"
#include <stdio.h>
#include <i86.h>
#include <string.h>
#include "pal_grab_sample.h"
#include "pal_grab_check.h"
static int live,watch,spin_test,tick_test,auto_test;
static unsigned spin_steps,spin_mask;
static unsigned marker_mask,marker_before;
static unsigned char marker_upper(unsigned char ch)
{
    if(ch>='a' && ch<='z') return (unsigned char)(ch-'a'+'A');
    return ch;
}
static unsigned watch_markers(const PAL_VddTextFrame *f)
{
    unsigned r,c,mask=0;
    const char *token;
    for(r=0;r<25;++r) {
        const unsigned char *row=f->cells+r*160;
        token=marker_upper(row[0])=='A'?"ALPHA366":"BRAVO366";
        for(c=0;c<8 && marker_upper(row[c*2])==(unsigned char)token[c];++c) {}
        if(c<8) continue;
        for(;c<80 && row[c*2]==' ';++c) {}
        if(c==80) mask|=token[0]=='A'?1u:2u;
    }
    return mask;
}
static void observe_spin(const PAL_VddTextFrame *f)
{
    static const char *labels[]={"ALPHA366","BRAVO366","FINISHED"};
    const unsigned char *row=f->cells+20*160;
    unsigned n,i;
    for(n=0;n<3;++n) {
        for(i=0;i<80;++i) {
            if(row[2*i+1]!=0x1f ||
               marker_upper(row[2*i])!=(unsigned char)(i<8?labels[n][i]:' ')) break;
        }
        if(i==80) {
            spin_mask|=1u<<n;
            if(n==spin_steps) ++spin_steps;
            return;
        }
    }
}

static unsigned sequence,seen_mask,empty_polls,ticks,background,painted;
const PAL_VddTextFrame *pal_grab_receive(unsigned long,unsigned long,unsigned *,unsigned *);

const PAL_VddTextFrame *pal_grab_roundtrip(const PAL_VddTextFrame *,unsigned *);
static PAL_VddTextFrame frame;
static PAL_GrabBand band;
static PAL_GrabView view;
static int reported,dos_view,refreshing,posted;
static unsigned long verified_entry,visible_ticket;
static unsigned captures;
static unsigned activations,focuses,checks,keys,post_failures,failures,last_error;
static unsigned long first_ticket,last_seen,first_check,last_check;
static int first_rows=-1,refresh_rows=-1,announced;
#define PAL_REFRESH (WM_USER+36)
unsigned long pal_grab_dos_ticket(unsigned long);
unsigned long pal_grab_dos_verified(void);
const PAL_VddTextFrame *pal_grab_dos(unsigned long,unsigned long,unsigned *);
static const char report[]="A:\\PALDISP.TXT";

#define LAB_ID 0x7e51u
#define EMPTY_MARK "PALGRAB v0364 PRECHECK 7E51 EMPTY\n"
const PAL_VddTextFrame *pal_grab_remote(const PAL_VddTextFrame *,unsigned long,unsigned *);

static unsigned long lookup_api(unsigned id)
{
    union REGS in,out;
    struct SREGS seg;
    memset(&in,0,sizeof(in)); memset(&out,0,sizeof(out));
    segread(&seg);
    in.w.ax=0x1684; in.w.bx=id; seg.es=0;
    int86x(0x2f,&in,&out,&seg);
    return ((unsigned long)seg.es<<16)|out.w.di;
}

static int preflight(void)
{
    unsigned long vdd=lookup_api(10),lab=lookup_api(LAB_ID);
    FILE *f=fopen(report,"w");
    int ok=(vdd>>16) && !lab && !lookup_api(LAB_ID);
    if(!f) return 0;
    fputs(ok?EMPTY_MARK:"STOP: private ID occupied or missing VDD\n",f);
    fprintf(f,"VDD %08lX PALPM %08lX (neither called)\n",vdd,lab);
    return !fclose(f) && ok;
}

static int start_test(int remote)
{
    unsigned stage;
    unsigned long vdd,lab=0,expected=0;
    char line[80];
    FILE *f;
    if(remote) {
        f=fopen(report,"r");
        if(!f) return 0;
        stage=fgets(line,sizeof(line),f)!=0;
        if(stage && dos_view) stage=sscanf(line,auto_test?"PALDISP v0370 AUTO %8lX":tick_test?"PALDISP v0369 TICK %8lX":spin_test?"PALDISP v0368 BUSY %8lX":watch?"PALDISP v0366 WATCH %8lX":live?"PALDISP v0365 LIVE %8lX":"PALDISP v0362 DOS %8lX",&expected)==1;
        else if(stage) stage=!strcmp(line,EMPTY_MARK);
        fclose(f);
        if(!stage) return 0;
    }
    vdd=lookup_api(10);
    if(remote) lab=lookup_api(LAB_ID);
    f=fopen(report,dos_view?"a":"w");
    if(!f) return 0;
    fprintf(f,"PALGRAB v0370 %s\nVDD %08lX (not called) PALPM %08lX\n",
            remote?"PALPM":"local",vdd,lab);
    if(remote && (!(vdd>>16) || !(lab>>16) || lab==vdd ||
                  lab!=lookup_api(LAB_ID) || vdd!=lookup_api(10))) {
        fputs("STOP: absent, unstable or aliased entry\n",f);
        fclose(f);
        return 0;
    }
    if(fclose(f)) return 0;
    view.frame=pal_grab_roundtrip(&frame,&stage);
    if(view.frame && dos_view) {
        view.frame=pal_grab_dos(lab,expected,&stage);
        if(view.frame) {
            memcpy(&frame,view.frame,sizeof(frame));
            view.frame=&frame;
            if(watch) marker_before=watch_markers(&frame);
            verified_entry=lab;
            visible_ticket=pal_grab_dos_verified();
            captures=1;
            first_ticket=last_seen=visible_ticket;
            first_check=last_check=expected;
        }
    }
    else if(view.frame && remote) view.frame=pal_grab_remote(&frame,lab,&stage);
    f=fopen(report,"a");
    if(!f) return 0;
    if(view.frame && dos_view) fprintf(f,"PASS: DOS snapshot 8889 bytes match %08lX\n",expected);
    else if(view.frame) fprintf(f,"PASS: %s carry, protocol, 8889 bytes and cached read\n",
                           remote?"PALPM.386":"local");
    else fprintf(f,"FAIL: bridge stage %u\n",stage);
    if(fclose(f)) return 0;
    return view.frame!=0;
}
static unsigned word_at(const unsigned char *p)
{
    return p[0]|((unsigned)p[1]<<8);
}
static unsigned long long_at(const unsigned char *p)
{
    return word_at(p)|((unsigned long)word_at(p+2)<<16);
}
static int names(FILE *in,FILE *out,unsigned long at,unsigned long size)
{
    char name[256];
    unsigned char ord[2];
    int n;
    unsigned i;
    if(!size) return 1;
    if(at>0x7fffffffUL || fseek(in,(long)at,SEEK_SET)) return 0;
    for(i=0;i<512 && size;++i) {
        n=fgetc(in);
        if(!n) return 1;
        if(n<0 || size<(unsigned)n+3u || fread(name,1,n,in)!=(unsigned)n ||
           fread(ord,1,2,in)!=2) return 0;
        name[n]=0;
        fprintf(out,"%u %s\n",word_at(ord),name);
        size-=(unsigned)n+3u;
    }
    return 0;
}
static int inventory(FILE *in,FILE *out)
{
    unsigned char h[64],b[6];
    unsigned long ne;
    unsigned ordinal=1,left,n,type,len,res,mod,flags;
    if(fread(h,1,64,in)!=64 || memcmp(h,"MZ",2)) return 0;
    ne=long_at(h+60);
    if(ne>0x7ffe0000UL || fseek(in,(long)ne,SEEK_SET) ||
       fread(h,1,64,in)!=64 || memcmp(h,"NE",2)) return 0;
    res=word_at(h+38); mod=word_at(h+40);
    if(mod<res || res<64) return 0;
    fputs("Resident names (0 = module)\n",out);
    if(!names(in,out,ne+res,mod-res)) return 0;
    fputs("Nonresident names (0 = description)\n",out);
    if(!names(in,out,long_at(h+44),word_at(h+32))) return 0;
    fputs("Exported ordinals including unnamed entries\n",out);
    left=word_at(h+6);
    if(fseek(in,(long)(ne+word_at(h+4)),SEEK_SET)) return 0;
    while(left) {
        if(fread(b,1,1,in)!=1) return 0;
        n=b[0];
        if(!n) return 1;
        if(left<2 || fread(b,1,1,in)!=1 || ordinal+n>4096) return 0;
        type=b[0]; left-=2;
        if(!type) { ordinal+=n; continue; }
        len=type==255?6:3;
        while(n--) {
            if(left<len || fread(b,1,len,in)!=len) return 0;
            flags=b[0];
            if(flags&1) fprintf(out,"%u flags=%02X\n",ordinal,flags);
            ++ordinal; left-=len;
        }
    }
    return 0;
}
static void record(int rows)
{
    char file[128],path[260];
    unsigned n;
    FILE *in=0,*out=fopen(report,"a");
    if(!out) { MessageBox(0,"Cannot write A:\\PALDISP.TXT","PALGRAB",MB_OK); return; }
    fprintf(out,"Received frame GDI rows %d/%u\n",rows,view.height_rows);
    if(dos_view) { fclose(out); return; }
    n=GetPrivateProfileString("boot","386grabber","",file,sizeof(file),"SYSTEM.INI");
    fprintf(out,"[boot] 386grabber=%s\n",file);
    if(n && n<sizeof(file)-1) {
        if(strpbrk(file,"\\/:")) strcpy(path,file);
        else {
            n=GetSystemDirectory(path,sizeof(path));
            if(!n || n>=sizeof(path)-strlen(file)-1) path[0]=0;
            else { strcat(path,"\\"); strcat(path,file); }
        }
        fprintf(out,"File %s\n",path);
        if(*path) in=fopen(path,"rb");
    }
    if(!in) fputs("Configured file unavailable\n",out);
    else {
        if(!inventory(in,out)) fputs("Incomplete NE metadata\n",out);
        fclose(in);
    }
    if(fclose(out)) MessageBox(0,"Report write failed","PALGRAB",MB_OK);
}
static unsigned scroll_y;

static void set_field(unsigned offset,unsigned value)
{
    view.prefix[offset]=(unsigned char)value;
    view.prefix[offset+1]=(unsigned char)(value>>8);
}

/* The DOS helper replaces the report. Retain the entire session summary
 * here so a later /SNAP cannot erase the first capture's evidence. */
static int session_report(const char *event)
{
    FILE *f=fopen(report,"a");
    int ok;
    if(!f) return 0;
    ok=fprintf(f,"PALGRAB v0370 %s captures=%u first=%lu visible=%lu observed=%lu\n"
                 "checksums=%08lX/%08lX first_rows=%d refresh_rows=%d\n"
                 "activate=%u focus=%u checks=%u F5=%u post_fail=%u failures=%u last_error=%u\n",
               event,captures,first_ticket,visible_ticket,last_seen,
               first_check,last_check,first_rows,refresh_rows,
               activations,focuses,checks,keys,post_failures,failures,last_error)>0;
    if(spin_test && ok)
        ok=fprintf(f,"%s ticks=%u accepted=%u background=%u painted=%u baseline=%u markers=%u transient=%u ordered=%u empty=%u\n",
                   auto_test?"AUTO":tick_test?"TICK":"BUSY",ticks,captures-1,background,painted,marker_before,marker_mask,spin_mask,spin_steps,empty_polls)>0;
    else if(watch && ok)
        ok=fprintf(f,"WATCH ticks=%u accepted=%u background=%u last=%u empty=%u painted=%u baseline=%u markers=%u\n",
                   ticks,captures-1,background,sequence,empty_polls,painted,marker_before,marker_mask)>0;
    else if(live && ok)
        ok=fprintf(f,"LIVE ticks=%u accepted=%u background=%u last=%u mask=%03X empty=%u painted=%u\n",
                   ticks,captures-1,background,sequence,seen_mask,empty_polls,painted)>0;
    return !fclose(f) && ok;
}

static void refresh_dos(HWND win)
{
    const PAL_VddTextFrame *next;
    unsigned long ticket,expected,vdd;
    unsigned stage=1,seq=0;
    char line[96];
    FILE *f;
    if(!verified_entry || view.busy || refreshing) return;
    refreshing=1;
    ++checks;
    vdd=lookup_api(10);
    if(!(vdd>>16) || vdd==verified_entry || lookup_api(LAB_ID)!=verified_entry)
        goto keep;
    stage=2;
    last_seen=ticket=pal_grab_dos_ticket(verified_entry);
    if(!ticket && live) { ++empty_polls; goto finish; }
    if(!ticket) goto keep;
    if(ticket==visible_ticket) goto finish;
    if(live) {
        next=pal_grab_receive(verified_entry,first_check,&seq,&stage);
        if(next && (seq<=sequence || (!watch && seq>10))) { stage=6; goto keep; }
        expected=next?pal_frame_check(next):0;
    } else {
        stage=3;
        f=fopen(report,"r");
        if(!f) goto keep;
        if(!fgets(line,sizeof(line),f) ||
           sscanf(line,"PALDISP v0362 DOS %8lX",&expected)!=1) {
            fclose(f); stage=4; goto keep;
        }
        fclose(f);
        next=pal_grab_dos(verified_entry,expected,&stage);
    }
    if(!next) goto keep;
    stage=5;
    if(ticket!=pal_grab_dos_verified() || ticket!=pal_grab_dos_ticket(verified_entry)) goto keep;
    memcpy(&frame,next,sizeof(frame));
    visible_ticket=ticket;
    last_check=expected;
    ++captures;
    if(++view.wanted==view.shown) ++view.wanted;
    view.wanted_phase=1;
    view.rows=0;
    InvalidateRect(win,NULL,FALSE);
    UpdateWindow(win);
    refresh_rows=view.rows;
    if(live) {
        if(watch) marker_mask|=watch_markers(&frame);
        if(spin_test) observe_spin(&frame);
        sequence=seq;
        if(seq<=16) seen_mask|=1u<<(seq-1);
        if(GetActiveWindow()!=win) ++background;
        if(refresh_rows>0) ++painted;
        if(spin_test) sprintf(line,"PALGRAB - %s - verified %u of 3",auto_test?"AUTO":tick_test?"TICK":"BUSY",spin_steps);
        else if(watch) sprintf(line,"PALGRAB - WATCH - change %u - received %u",seq,captures-1);
        else sprintf(line,"PALGRAB - LIVE - frame %u/10 - received %u",seq,captures-1);
        SetWindowText(win,line);
        if(!watch && seq==10) KillTimer(win,1);
        goto finish;
    }
    sprintf(line,"PALGRAB - VIEW ONLY - capture %u",captures);
    SetWindowText(win,line);
    if(!session_report("verified")) SetWindowText(win,"PALGRAB - report write failed");
    if(!announced) {
        announced=1;
        MessageBox(win,"Second DOS capture received and verified.\n"
                       "Click OK, then close this viewer with Alt+F4.",
                   "PALGRAB - refresh verified",MB_OK);
    }
    goto finish;
keep:
    ++failures;
    last_error=stage;
    sprintf(line,"PALGRAB - previous image retained (stage %u)",stage);
    SetWindowText(win,line);
    if(!live) session_report("retained");
finish:
    refreshing=0;
}

LONG FAR PASCAL __export viewer(HWND win,UINT msg,WPARAM wp,LPARAM lp)
{
    PAINTSTRUCT ps;
    HDC dc;
    RECT dirty;
    int rows=0;
    if(dos_view && msg==WM_CLOSE) {
        if(refreshing) return 0;
        refreshing=1;
        if(!session_report("closed"))
            MessageBox(win,"Cannot append A:\\PALDISP.TXT","PALGRAB",MB_OK);
        DestroyWindow(win);
        return 0;
    }
    if(dos_view && !live && ((msg==WM_ACTIVATE && wp) || msg==WM_SETFOCUS ||
                    (msg==WM_KEYDOWN && wp==VK_F5))) {
        if(msg==WM_ACTIVATE) ++activations;
        else if(msg==WM_SETFOCUS) ++focuses;
        else ++keys;
        if(!posted && !refreshing) {
            posted=PostMessage(win,PAL_REFRESH,0,0)!=0;
            if(!posted) ++post_failures;
        }
        if(msg==WM_KEYDOWN) return 0;
    }
    if(msg==PAL_REFRESH) {
        posted=0;
        if(dos_view && !IsIconic(win)) refresh_dos(win);
        return 0;
    }
    if(msg==WM_PAINT) {
        dc=BeginPaint(win,&ps);
        if(!view.busy) {
            set_field(PAL_EP_DC,(unsigned)dc);
            set_field(PAL_EP_LEFT,ps.rcPaint.left);
            set_field(PAL_EP_TOP,ps.rcPaint.top);
            set_field(PAL_EP_RIGHT,ps.rcPaint.right);
            set_field(PAL_EP_BOTTOM,ps.rcPaint.bottom);
            set_field(PAL_EP_Y,scroll_y);
            view.rows=0;
            if(GetDisplayUpd(view.prefix,0,0,0) && (dos_view || (
               ps.rcPaint.top<=7*16-(int)scroll_y && ps.rcPaint.bottom>=11*16-(int)scroll_y)))
                UpdateScreen(view.prefix,0,0,0);
            else PaintScreen(view.prefix);
            rows=view.rows;
            set_field(PAL_EP_DC,0);
        }
        EndPaint(win,&ps);
        if(!reported && !ps.rcPaint.top && ps.rcPaint.bottom>=256) {
            reported=1; first_rows=rows; record(rows);
        }
        return 0;
    }
    if(!dos_view && msg==WM_KEYDOWN && (wp==VK_DOWN || wp==VK_UP)) {
        scroll_y=wp==VK_DOWN?16:0;
        InvalidateRect(win,NULL,TRUE);
        return 0;
    }
    if(live && msg==WM_TIMER) {
        if(wp==1 && (watch || sequence<10) && !IsIconic(win)) {
            ++ticks;
            refresh_dos(win);
        }
        return 0;
    }
    if(msg==WM_TIMER) {
        /* Only the underline and the blinking label change. */
        view.wanted_phase=!view.wanted_phase;
        if(++view.wanted==view.shown) ++view.wanted;
        if(dos_view) GetClientRect(win,&dirty);
        else SetRect(&dirty,33*8-16,7*16-(int)scroll_y,43*8-16,11*16-(int)scroll_y);
        InvalidateRect(win,&dirty,FALSE);
        return 0;
    }
    if(msg==WM_DESTROY) { KillTimer(win,1); pal_grab_bind(0); PostQuitMessage(0); return 0; }
    return DefWindowProc(win,msg,wp,lp);
}
int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR line,int show)
{
    WNDCLASS wc;
    MSG msg;
    HWND win;
    int remote;
    RECT bounds;
    (void)show;
    if(prev || (GetWinFlags()&0x31UL)!=0x21UL) return 1;
    while(*line==' ') ++line;
    if(!lstrcmpi(line,"/CHECK")) {
        if(preflight()) MessageBox(0,"PASS: 7E51 empty. Keep PALDISP.TXT.","PALGRAB",MB_OK);
        else MessageBox(0,"STOP: Check PALDISP.TXT. Do not install PALPM.","PALGRAB",MB_OK);
        return 0;
    }
    auto_test=!lstrcmpi(line,"/AUTO");
    tick_test=auto_test || !lstrcmpi(line,"/TICK");
    spin_test=tick_test || !lstrcmpi(line,"/BUSY");
    watch=spin_test || !lstrcmpi(line,"/WATCH");
    live=watch || !lstrcmpi(line,"/LIVE");
    dos_view=live || !lstrcmpi(line,"/DOS");
    remote=dos_view || !lstrcmpi(line,"/PM");
    if(*line && !remote) return 1;
    sample(&frame);
    if(!start_test(remote)) {
        MessageBox(0,"Check Enhanced mode and writable A:\\PALDISP.TXT for results.","PALGRAB",MB_OK);
        return 4;
    }
    view.work=&band; view.height_rows=dos_view?25:16;
    view.vm=dos_view?0x444f5331UL:0x87654321UL;
    set_field(PAL_EP_VM,(unsigned)view.vm);
    set_field(PAL_EP_VM+2,(unsigned)(view.vm>>16));
    set_field(PAL_EP_X,dos_view?0:16);
    view.phase=view.wanted_phase=1;
    pal_grab_bind(&view);
    memset(&wc,0,sizeof(wc));
    wc.lpfnWndProc=viewer; wc.hInstance=inst; wc.hCursor=LoadCursor(NULL,IDC_ARROW);
    /* Client height depends on caption metrics. Clear exposed margins
     * even when the update lies entirely below the 256-pixel sample. */
    wc.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName="PalGrab";
    if(!RegisterClass(&wc)) return 2;
    if(dos_view) {
        SetRect(&bounds,0,0,640,400);
        AdjustWindowRect(&bounds,WS_CAPTION|WS_SYSMENU,FALSE);
        win=CreateWindow("PalGrab",auto_test?"PALGRAB - AUTO - waiting for DOS":tick_test?"PALGRAB - TICK - waiting for DOS":spin_test?"PALGRAB - BUSY - waiting for DOS":watch?"PALGRAB - WATCH - waiting for DOS":live?"PALGRAB - LIVE - waiting for DOS":"PALGRAB - VIEW ONLY - capture 1",WS_CAPTION|WS_SYSMENU,
                         bounds.left,8,bounds.right-bounds.left,bounds.bottom-bounds.top,
                         NULL,NULL,inst,NULL);
    } else win=CreateWindow("PalGrab",remote?"Palettium - PALPM.386 transfer":"Palettium - local PM transfer",WS_CAPTION|WS_SYSMENU,
                     8,12,616,280,NULL,NULL,inst,NULL);
    if(!win) return 3;
    ShowWindow(win,SW_SHOWNORMAL); UpdateWindow(win);
    if(live && !SetTimer(win,1,350,NULL)) {
        session_report("timer unavailable");
        MessageBox(win,"Cannot start live timer","PALGRAB",MB_OK);
        DestroyWindow(win);
        return 5;
    }
    if(!dos_view) SetTimer(win,1,600,NULL);
    while(GetMessage(&msg,NULL,0,0)>0) { TranslateMessage(&msg); DispatchMessage(&msg); }
    return 0;
}
