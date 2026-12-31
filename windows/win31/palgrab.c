/* SPDX-License-Identifier: Apache-2.0 */
/* Disposable Win16 viewer. Never load the configured grabber as a DLL. */
#include "pal_grab_calls.h"
#include <stdio.h>
#include <i86.h>
#include <string.h>

const PAL_VddTextFrame *pal_grab_roundtrip(const PAL_VddTextFrame *,unsigned *);
static PAL_VddTextFrame frame;
static PAL_GrabBand band;
static PAL_GrabView view;
static int reported;
static const char report[]="A:\\PALDISP.TXT";

/* Address inventory only. The lookup result cannot enter the test bridge. */
static int start_test(void)
{
    union REGS in,out;
    struct SREGS seg;
    unsigned stage;
    FILE *f=fopen(report,"w");
    if(!f) return 0;
    fputs("PALGRAB v0360 Win16 local PM bridge\n",f);
    if((GetWinFlags()&0x31UL)!=0x21UL) {
        fputs("Need Windows 3.1 Enhanced mode\n",f);
        fclose(f);
        return 0;
    }
    fputs("Lookup only, external calls disabled\n",f);
    if(fclose(f)) return 0;
    memset(&in,0,sizeof(in)); memset(&out,0,sizeof(out));
    segread(&seg);
    in.w.ax=0x1684; in.w.bx=10; seg.es=0;
    int86x(0x2f,&in,&out,&seg);
    f=fopen(report,"a");
    if(!f) return 0;
    fprintf(f,"VDD ES:DI=%04X:%04X (not called)\n",(unsigned)seg.es,(unsigned)out.w.di);
    if(fclose(f)) return 0;
    view.frame=pal_grab_roundtrip(&frame,&stage);
    f=fopen(report,"a");
    if(!f) return 0;
    if(view.frame) fputs("PASS: local carry, protocol, 8889 bytes and cached read\n",f);
    else fprintf(f,"FAIL: local bridge stage %u\n",stage);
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
    fprintf(out,"Received frame GDI rows %d/16\n",rows);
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
static void sample(void)
{
    static const unsigned char letters[4][7]={
        {30,17,17,30,16,16,16},{14,17,17,31,17,17,17},
        {16,16,16,16,16,16,31},{31,4,4,4,4,4,4}};
    static const char label[]="PALETTIUM";
    static const unsigned char extra[4][7]={
        {31,16,16,30,16,16,31},{14,4,4,4,4,4,14},
        {17,17,17,17,17,17,14},{17,27,21,21,17,17,17}};
    unsigned i,j;
    frame.pel_mask=255; frame.planes=15; frame.mode=8;
    memset(frame.glyph[219],255,16);
    for(i=0;i<16;++i) {
        frame.palette[i]=(unsigned char)i;
        for(j=0;j<3;++j)
            frame.dac[i][j]=(unsigned char)(((i&(4u>>j))?42:0)+(i>=8?21:0));
        if(i==6) frame.dac[i][1]=21;
        for(j=0;j<4;++j) {
            frame.cells[2*(3*80+6+4*i+j)]=219;
            frame.cells[2*(3*80+6+4*i+j)+1]=(unsigned char)i;
        }
    }
    for(i=0;i<8;++i)
        for(j=0;j<14;++j)
            frame.glyph[(unsigned)"PALTEIUM"[i]][j+1]=(unsigned char)
                ((i<4?letters[i][j/2]:extra[i-4][j/2])<<2);
    for(i=0;i<9;++i) {
        frame.cells[2*(7*80+33+i)]=(unsigned char)label[i];
        frame.cells[2*(7*80+33+i)+1]=0x1f;
        frame.cells[2*(10*80+33+i)]=(unsigned char)label[i];
        frame.cells[2*(10*80+33+i)+1]=0x8e;
    }
    i=7*80+42;
    frame.cells[2*i+1]=15;
    frame.cursor[0]=13; frame.cursor[1]=15;
    frame.cursor[2]=(unsigned char)(i>>8); frame.cursor[3]=(unsigned char)i;
}
static unsigned scroll_y;

static void set_field(unsigned offset,unsigned value)
{
    view.prefix[offset]=(unsigned char)value;
    view.prefix[offset+1]=(unsigned char)(value>>8);
}

LONG FAR PASCAL __export viewer(HWND win,UINT msg,WPARAM wp,LPARAM lp)
{
    PAINTSTRUCT ps;
    HDC dc;
    RECT dirty;
    int rows=0;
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
            if(GetDisplayUpd(view.prefix,0,0,0) &&
               ps.rcPaint.top<=7*16-(int)scroll_y && ps.rcPaint.bottom>=11*16-(int)scroll_y)
                UpdateScreen(view.prefix,0,0,0);
            else PaintScreen(view.prefix);
            rows=view.rows;
            set_field(PAL_EP_DC,0);
        }
        EndPaint(win,&ps);
        if(!reported && !ps.rcPaint.top && ps.rcPaint.bottom>=256) {
            reported=1; record(rows);
        }
        return 0;
    }
    if(msg==WM_KEYDOWN && (wp==VK_DOWN || wp==VK_UP)) {
        scroll_y=wp==VK_DOWN?16:0;
        InvalidateRect(win,NULL,TRUE);
        return 0;
    }
    if(msg==WM_TIMER) {
        /* Only the underline and the blinking label change. */
        view.wanted_phase=!view.wanted_phase;
        if(++view.wanted==view.shown) ++view.wanted;
        SetRect(&dirty,33*8-16,7*16-(int)scroll_y,43*8-16,11*16-(int)scroll_y);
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
    (void)line; (void)show;
    if(prev) return 1;
    sample();
    if(!start_test()) {
        MessageBox(0,"Check Enhanced mode and writable A:\\PALDISP.TXT for results.","PALGRAB",MB_OK);
        return 4;
    }
    view.work=&band; view.height_rows=16;
    view.vm=0x87654321UL;
    set_field(PAL_EP_VM,(unsigned)view.vm);
    set_field(PAL_EP_VM+2,(unsigned)(view.vm>>16));
    set_field(PAL_EP_X,16);
    view.phase=view.wanted_phase=1;
    pal_grab_bind(&view);
    memset(&wc,0,sizeof(wc));
    wc.lpfnWndProc=viewer; wc.hInstance=inst; wc.hCursor=LoadCursor(NULL,IDC_ARROW);
    /* Client height depends on caption metrics. Clear exposed margins
     * even when the update lies entirely below the 256-pixel sample. */
    wc.hbrBackground=(HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName="PalGrab";
    if(!RegisterClass(&wc)) return 2;
    win=CreateWindow("PalGrab","Palettium - local PM transfer (Up / Down)",WS_CAPTION|WS_SYSMENU,
                     8,12,616,280,NULL,NULL,inst,NULL);
    if(!win) return 3;
    ShowWindow(win,SW_SHOWNORMAL); UpdateWindow(win);
    SetTimer(win,1,600,NULL);
    while(GetMessage(&msg,NULL,0,0)>0) { TranslateMessage(&msg); DispatchMessage(&msg); }
    return 0;
}
