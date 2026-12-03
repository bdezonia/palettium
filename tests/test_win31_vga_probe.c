/* Exercise the actual PALVGA WinMain against public GDI API simulation.
 * This verifies probe sequencing/reporting, not real VGA.DRV semantics. */
#include "windows.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int WinMain(HINSTANCE,HINSTANCE,LPSTR,int);
#define REPORT "C:\\PALVGA.TXT"
#define CHECK(e) do { if(!(e)) { \
    fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#e); return 1; \
} } while(0)
#define REQUIRE(e) do { if(!(e)) { \
    fprintf(stderr,"bad simulated GDI call line %d: %s\n",__LINE__,#e); exit(1); \
} } while(0)

static const DWORD rgb[16]={
    0,0x800000,0x008000,0x808000,0x000080,0x800080,0x008080,0xC0C0C0,
    0x808080,0xFF0000,0x00FF00,0xFFFF00,0x0000FF,0xFF00FF,0x00FFFF,0xFFFFFF
};
typedef struct Obj {
    int alive,w,h;
    unsigned char pixels[640*480UL];
} Obj;
static Obj objs[3];
static int selections[4],alive[4];
static int plane_count,short_copy,fail_huge,alter_color,screen_live;
static unsigned writes,reads,copies,dumps,messages,allocated;
static char report[20000];

static Obj *target(HDC dc)
{
    REQUIRE(dc>=2 && dc<=3 && alive[dc]);
    REQUIRE(selections[dc]>=1 && selections[dc]<=2);
    REQUIRE(objs[selections[dc]].alive);
    return &objs[selections[dc]];
}
static unsigned index_of(DWORD c)
{
    unsigned i;
    for(i=0;i<16;++i) if(rgb[i]==c) return i;
    REQUIRE(0); return 0;
}
static unsigned long position(Obj *b,int x,int y)
{
    REQUIRE(x>=0 && x<b->w && y>=0 && y<b->h);
    return (unsigned long)y*b->w+x;
}
HDC GetDC(HWND w) { REQUIRE(!w && !screen_live); screen_live=1; return 1; }
int ReleaseDC(HWND w,HDC dc)
{ REQUIRE(!w && dc==1 && screen_live); screen_live=0; return 1; }
int GetDeviceCaps(HDC dc,int cap)
{
    REQUIRE(dc==1 && screen_live);
    switch(cap) {
    case HORZRES: return 640;
    case VERTRES: return 480;
    case PLANES: return plane_count;
    case BITSPIXEL: return plane_count==4?1:8;
    case NUMCOLORS: return 16;
    case RASTERCAPS: return 1;
    }
    REQUIRE(0); return 0;
}
COLORREF GetNearestColor(HDC dc,COLORREF c)
{ REQUIRE(dc==1 && screen_live); return c; }
HDC CreateCompatibleDC(HDC dc)
{
    int j;
    REQUIRE(dc==1 && screen_live);
    for(j=2;j<4;++j) if(!alive[j]) {
        alive[j]=1; selections[j]=j+10; return j;
    }
    REQUIRE(0); return 0;
}
HBITMAP CreateCompatibleBitmap(HDC dc,int w,int h)
{
    int j=w==19?1:2;
    REQUIRE(dc==1 && screen_live && !objs[j].alive);
    REQUIRE((w==19 && h==3)||(w==640 && h==480));
    if(j==2 && fail_huge) return 0;
    objs[j].alive=1; objs[j].w=w; objs[j].h=h;
    ++allocated; return j;
}
int GetObject(HBITMAP b,int sz,LPSTR dst)
{
    BITMAP *bm=(BITMAP *)dst;
    Obj *o=&objs[b];
    REQUIRE(b>=1 && b<=2 && o->alive && sz==sizeof(*bm));
    bm->bmType=0; bm->bmWidth=o->w; bm->bmHeight=o->h;
    bm->bmWidthBytes=((o->w+15)/16)*2; bm->bmPlanes=4; bm->bmBitsPixel=1;
    bm->bmBits=0; return sz;
}
HBITMAP SelectObject(HDC dc,HBITMAP b)
{
    int old;
    REQUIRE(dc>=2 && dc<=3 && alive[dc]);
    REQUIRE((b>=1 && b<=2 && objs[b].alive)||b==dc+10);
    old=selections[dc]; selections[dc]=b; return old;
}
int PatBlt(HDC dc,int x,int y,int w,int h,DWORD rop)
{
    Obj *b=target(dc);
    REQUIRE(x==0 && y==0 && w==b->w && h==b->h && rop==BLACKNESS);
    memset(b->pixels,0,sizeof(b->pixels)); return 1;
}
COLORREF SetPixel(HDC dc,int x,int y,COLORREF c)
{
    Obj *b=target(dc);
    ++writes; b->pixels[position(b,x,y)]=(unsigned char)index_of(c);
    return c;
}
COLORREF GetPixel(HDC dc,int x,int y)
{
    Obj *b=target(dc);
    ++reads;
    if(alter_color && x==0 && y==0) return 0x123456UL;
    return rgb[b->pixels[position(b,x,y)]];
}
long GetBitmapBits(HBITMAP b,long bytes,LPSTR dst)
{
    static const unsigned public_index[16]={0,4,2,6,1,5,3,8,7,12,10,14,9,13,11,15};
    int x,y,p;
    REQUIRE(b==1 && objs[b].alive && bytes==48);
    REQUIRE(selections[2]!=b && selections[3]!=b);
    ++dumps;
    memset(dst,0,48);
    for(p=0;p<4;++p) for(y=0;y<3;++y) for(x=0;x<19;++x) {
        if(public_index[objs[b].pixels[position(&objs[b],x,y)]]&(1u<<p))
            ((unsigned char *)dst)[(y*4+p)*4+x/8]|=(unsigned char)(128u>>(x%8));
    }
    return short_copy?47:48;
}
int BitBlt(HDC dst,int x,int y,int w,int h,HDC src,int sx,int sy,DWORD rop)
{
    Obj *a=target(dst),*b=target(src);
    int i,j;
    REQUIRE(x==0 && y==0 && w==19 && h==3 && sx==0 && rop==SRCCOPY);
    REQUIRE(sy==0 || sy==203 || sy==407 || sy==477);
    for(j=0;j<h;++j) for(i=0;i<w;++i)
        a->pixels[position(a,i,j)]=b->pixels[position(b,sx+i,sy+j)];
    ++copies; return 1;
}
int DeleteDC(HDC dc)
{ REQUIRE(dc>=2 && dc<=3 && alive[dc]); alive[dc]=0; selections[dc]=0; return 1; }
int DeleteObject(HBITMAP b)
{
    REQUIRE(b>=1 && b<=2 && objs[b].alive);
    REQUIRE(selections[2]!=b && selections[3]!=b);
    objs[b].alive=0; return 1;
}
DWORD GetWinFlags(void) { return 0xC29; }
int GetPrivateProfileString(const char *s,const char *k,const char *d,
                            char *out,int n,const char *f)
{
    (void)d; REQUIRE(!strcmp(s,"boot") && !strcmp(k,"display.drv") &&
                     !strcmp(f,"SYSTEM.INI") && n>8);
    strcpy(out,"VGA.DRV"); return 7;
}
int MessageBox(HWND w,const char *s,const char *t,unsigned flags)
{
    (void)flags; REQUIRE(w==0 && strstr(t,"v0140") && strstr(s,"Report saved"));
    ++messages; return IDYES;
}
static int run(int planes,int short_read,int huge_fail,int wrong)
{
    FILE *f;
    size_t n;
    int rc;
    plane_count=planes; short_copy=short_read; fail_huge=huge_fail; alter_color=wrong;
    writes=reads=copies=dumps=messages=allocated=0;
    rc=WinMain(0,0,0,0);
    CHECK(!screen_live && !alive[2] && !alive[3] &&
          !objs[1].alive && !objs[2].alive && messages==1);
    f=fopen(REPORT,"rt"); CHECK(f!=0);
    n=fread(report,1,sizeof(report)-1,f); report[n]=0;
    fclose(f); remove(REPORT);
    CHECK(strstr(report,"PALVGA BUILD v0140") && strstr(report,"display.drv=VGA.DRV"));
    if(planes!=4) {
        CHECK(rc!=0 && strstr(report,"REFUSED") && !allocated && !writes);
    } else if(short_read || wrong) {
        CHECK(rc!=0 && strstr(report,"SMALL FAIL") && dumps==5 && copies==4);
    } else if(huge_fail) {
        CHECK(rc!=0 && strstr(report,"ERROR huge allocate") && dumps==1);
    } else {
        CHECK(rc==0 && strstr(report,"RESULT PASS") && strstr(report,"HUGE rows 203..205"));
        CHECK(writes==285 && reads==513 && copies==4 && dumps==5);
        CHECK(strstr(report,"GetBitmapBits requested=48 returned=48"));
        CHECK(strstr(report,"raw: 0E 8F 00 00")); /* independently known row 0 plane 0 */
    }
    return 0;
}
int main(void)
{
    CHECK(!run(4,0,0,0));
    CHECK(!run(1,0,0,0));
    CHECK(!run(4,1,0,0));
    CHECK(!run(4,0,1,0));
    CHECK(!run(4,0,0,1));
    puts("PASS: PALVGA actual EXE logic: readback, crops, byte report, refusal, short read and cleanup");
    return 0;
}
