/* SPDX-License-Identifier: Apache-2.0 */
/* Isolated Win16 CPU/selector calibration. Only application-owned RAM;
 * no VxD, port access, VGA, BIOS, global KERNEL selector or INI change. */
#include <windows.h>
#include <i86.h>
#include <stdio.h>
#include "pal_pm_selector.h"

static int observe(FILE *f,const char *name,unsigned short sel,int expect)
{
    PAL_PmSelectorObservation o;
    int good;
    pal_pm_observe16(sel,&o);
    good=pal_pm_selector_is_window(sel,&o);
    fprintf(f,"%s SEL=%04X CPL=%u FLAGS=%04X LAR=%08lX LSL=%08lX %s\n",
        name,sel,o.cpl,o.flags,o.rights,o.limit,good?"WINDOW":"REFUSED");
    fflush(f);
    return good==expect;
}
static unsigned char pattern(unsigned long i)
{
    return (unsigned char)((i^(i>>8)^0x5aUL)&255UL);
}

static int run(FILE *f)
{
    HGLOBAL h=0;
    void FAR *p=0;
    unsigned short sel=0,original;
    volatile unsigned char FAR *a;
    volatile unsigned char FAR *b;
    unsigned long i,base;
    int ok=0;
    if(!(GetWinFlags()&WF_ENHANCED)) {
        fprintf(f,"REFUSED: Enhanced mode required\n"); return 0;
    }
    if(!observe(f,"NULL",0,0)) return 0;
    h=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,65536UL);
    if(!h || GlobalSize(h)<65536UL) goto done;
    p=GlobalLock(h);
    if(!p || FP_OFF(p)!=0) goto done;
    original=FP_SEG(p);
    base=GetSelectorBase(original);
    if(!base || GetSelectorLimit(original)<0xffffUL) goto done;
    /* Allocate an alias of only our own locked block. Never change
     * the original Windows allocation descriptor or __A000H. */
    sel=AllocSelector(original);
    if(!sel || (sel&0xfffcu)==(original&0xfffcu)) {
        sel=0; goto done;
    }
    SetSelectorLimit(sel,0xffffUL);
    if(GetSelectorBase(sel)!=base ||
       !observe(f,"OWNED-64K",sel,1)) goto done;
    fprintf(f,"BEGIN owned RAM alias access\n"); fflush(f);
    a=(volatile unsigned char FAR *)p;
    b=(volatile unsigned char FAR *)MK_FP(sel,0);
    for(i=0;i<65536UL;++i) b[(unsigned short)i]=pattern(i);
    for(i=0;i<65536UL;++i)
        if(a[(unsigned short)i]!=pattern(i)) goto mismatch;
    for(i=0;i<65536UL;++i) a[(unsigned short)i]=(unsigned char)~pattern(i);
    for(i=0;i<65536UL;++i)
        if(b[(unsigned short)i]!=(unsigned char)~pattern(i)) goto mismatch;
    fprintf(f,"RAM alias both directions: 65536/65536 each\n");
    fflush(f);
    /* Do not dereference the narrowed alias. Only inspect it. */
    SetSelectorLimit(sel,0x0fffUL);
    if(GetSelectorLimit(sel)!=0x0fffUL || !observe(f,"OWNED-4K",sel,0)) goto done;
    ok=1; goto done;
mismatch:
    fprintf(f,"RAM mismatch at %08lX\n",i);
done:
    if(sel && FreeSelector(sel)!=0) {
        fprintf(f,"Alias release failed; do not explicitly free referenced block\n");
        return 0;
    }
    if(p) GlobalUnlock(h);
    if(h && GlobalFree(h)!=0) ok=0;
    return ok;
}

int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR cmd,int show)
{
    FILE *f;
    int ok;
    (void)inst; (void)prev; (void)cmd; (void)show;
    f=fopen("C:\\PALPSEL.TXT","wt");
    if(!f) { MessageBox(0,"Cannot open C:\\PALPSEL.TXT","PALPSEL",MB_OK); return 1; }
    fprintf(f,"PALETTIUM v0256 selector calibration\n"); fflush(f);
    ok=run(f);
    fprintf(f,"%s\n",ok?"PASS: owned RAM calibration":"FAIL: owned RAM calibration");
    fclose(f);
    MessageBox(0,ok?"PASS - C:\\PALPSEL.TXT":"FAIL - C:\\PALPSEL.TXT","PALPSEL",MB_OK);
    return ok?0:1;
}
