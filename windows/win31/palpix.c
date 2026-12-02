/* Optional Win16 GDI point probe. No driver imports or screen writes.
 * Test the public GDI API, not a direct driver call. */
#include <windows.h>

static void probe(HDC screen, int w, int h, LPSTR report)
{
    HDC mem;
    HBITMAP bmp;
    HANDLE old;
    COLORREF black, red, white, before, wr, rd, ww, rw, neighbor, fill;
    BOOL cleared, painted;
    int y;
    mem=CreateCompatibleDC(screen);
    bmp=CreateCompatibleBitmap(screen,w,h);
    if (!mem || !bmp) {
        wsprintf(report,"%dx%d: allocation failed",w,h);
        if (bmp) DeleteObject(bmp);
        if (mem) DeleteDC(mem);
        return;
    }
    old=SelectObject(mem,bmp);
    if (!old) {
        wsprintf(report,"%dx%d: SelectObject failed",w,h);
        DeleteObject(bmp);
        DeleteDC(mem);
        return;
    }
    /* Last row of a large 8bpp DDB lies beyond its first 64KiB. */
    y=h-2;
    black=GetNearestColor(mem,RGB(0,0,0));
    red=GetNearestColor(mem,RGB(255,0,0));
    white=GetNearestColor(mem,RGB(255,255,255));
    cleared=PatBlt(mem,0,0,w,h,BLACKNESS);
    before=GetPixel(mem,5,y);
    wr=SetPixel(mem,5,y,RGB(255,0,0));
    rd=GetPixel(mem,5,y);
    ww=SetPixel(mem,6,y,RGB(255,255,255));
    rw=GetPixel(mem,6,y);
    neighbor=GetPixel(mem,7,y);
    painted=PatBlt(mem,8,y,1,1,WHITENESS);
    fill=GetPixel(mem,8,y);
    wsprintf(report,"%dx%d PASS=%u\r\nblack %08lX before %08lX neighbor %08lX\r\nred %08lX Set %08lX Get %08lX\r\nwhite %08lX Set %08lX Get %08lX\r\nPatBlt %u Get %08lX",w,h,
        (unsigned)(cleared && painted && black!=0xffffffffUL && red!=0xffffffffUL &&
         white!=0xffffffffUL && before==black && neighbor==black &&
         wr==red && rd==red && ww==white && rw==white && fill==white),black,before,neighbor,red,wr,rd,white,ww,rw,
        (unsigned)painted,fill);
    SelectObject(mem,old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

int PASCAL WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR cmd,int show)
{
    HDC screen;
    char report[384];
    (void)inst; (void)prev; (void)cmd; (void)show;
    screen=GetDC((HWND)0);
    if (!screen) return 1;
    wsprintf(report,"POLYGONALCAPS=%04X RASTERCAPS=%04X BITSPIXEL=%u",
        (unsigned)GetDeviceCaps(screen,POLYGONALCAPS),
        (unsigned)GetDeviceCaps(screen,RASTERCAPS),
        (unsigned)GetDeviceCaps(screen,BITSPIXEL));
    MessageBox((HWND)0,report,"PALPIX device capabilities",MB_OK);
    probe(screen,32,32,report);
    MessageBox((HWND)0,report,"PALPIX ordinary DDB",MB_OK);
    probe(screen,320,240,report);
    MessageBox((HWND)0,report,"PALPIX large DDB",MB_OK);
    ReleaseDC((HWND)0,screen);
    return 0;
}
