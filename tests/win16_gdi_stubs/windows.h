/* Minimal public GDI API stub, only for PALVGA EXE host regression. */
#ifndef PALVGA_HOST_WINDOWS_H
#define PALVGA_HOST_WINDOWS_H
#include "../win16_stubs/windows.h"
typedef int HDC;
typedef int HBITMAP;
typedef DWORD COLORREF;
typedef struct BITMAP {
    int bmType,bmWidth,bmHeight,bmWidthBytes;
    unsigned char bmPlanes,bmBitsPixel;
    void *bmBits;
} BITMAP;
#define HORZRES 8
#define VERTRES 10
#define BITSPIXEL 12
#define PLANES 14
#define NUMCOLORS 24
#define RASTERCAPS 38
#define BLACKNESS 0x00000042UL
#define SRCCOPY 0x00CC0020UL
HDC GetDC(HWND);
int ReleaseDC(HWND,HDC);
int GetDeviceCaps(HDC,int);
COLORREF GetNearestColor(HDC,COLORREF);
HDC CreateCompatibleDC(HDC);
HBITMAP CreateCompatibleBitmap(HDC,int,int);
int GetObject(HBITMAP,int,LPSTR);
HBITMAP SelectObject(HDC,HBITMAP);
int PatBlt(HDC,int,int,int,int,DWORD);
COLORREF SetPixel(HDC,int,int,COLORREF);
COLORREF GetPixel(HDC,int,int);
long GetBitmapBits(HBITMAP,long,LPSTR);
int BitBlt(HDC,int,int,int,int,HDC,int,int,DWORD);
int DeleteDC(HDC);
int DeleteObject(HBITMAP);
#endif
