/* PALVGA v0140: reference Win16 GDI probe, no driver internals or I/O.
 * All drawing targets private memory DCs. Report survives without clipboard.
 * Public GetBitmapBits representation is NOT the private DDI BITMAP. */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#define REPORT "C:\\PALVGA.TXT"
#define W 19
#define H 3

static const DWORD colors[16] = {
    0x000000UL,0x800000UL,0x008000UL,0x808000UL,
    0x000080UL,0x800080UL,0x008080UL,0xC0C0C0UL,
    0x808080UL,0xFF0000UL,0x00FF00UL,0xFFFF00UL,
    0x0000FFUL,0xFF00FFUL,0x00FFFFUL,0xFFFFFFUL
};

static unsigned pattern(unsigned x,unsigned y)
{
    return (x+5u*y+(x/16u))&15u;
}

static int describe(FILE *f,HBITMAP b,int width,int height,BITMAP *bm)
{
    int n;
    memset(bm,0,sizeof(*bm));
    n=GetObject(b,sizeof(*bm),(LPSTR)bm);
    fprintf(f,"GetObject bytes=%d expected=%u type=%d width=%d height=%d "
              "pitch=%d planes=%u bits=%u\n",n,(unsigned)sizeof(*bm),
              (int)bm->bmType,(int)bm->bmWidth,(int)bm->bmHeight,
              (int)bm->bmWidthBytes,(unsigned)bm->bmPlanes,
              (unsigned)bm->bmBitsPixel);
    return n==(int)sizeof(*bm) && bm->bmWidth==width &&
           bm->bmHeight==height && bm->bmWidthBytes>0 &&
           bm->bmPlanes==4 && bm->bmBitsPixel==1;
}

static int draw_rows(FILE *f,HDC dc,unsigned y0,unsigned n)
{
    unsigned x,y;
    int ok=1;
    for(y=y0;y<y0+n;++y) {
        for(x=0;x<W;++x) {
            DWORD want=colors[pattern(x,y)];
            DWORD actual=SetPixel(dc,(int)x,(int)y,want);
            if(actual!=want) {
                fprintf(f,"SetPixel x=%u y=%u requested=%06lX returned=%08lX\n",
                        x,y,(unsigned long)want,(unsigned long)actual);
                ok=0;
            }
        }
    }
    return ok;
}

static int read_rows(FILE *f,HDC dc,unsigned dest_y,unsigned source_y,unsigned n)
{
    unsigned x,y;
    int ok=1;
    for(y=0;y<n;++y) {
        fprintf(f,"pixels y=%u source_y=%u:",dest_y+y,source_y+y);
        for(x=0;x<W;++x) {
            DWORD value=GetPixel(dc,(int)x,(int)(dest_y+y));
            fprintf(f," %06lX",(unsigned long)value);
            if(value!=colors[pattern(x,source_y+y)]) ok=0;
        }
        fputc('\n',f);
    }
    return ok;
}

/* Deselect before public GetBitmapBits. Only request small, bounded data.
 * Print every returned byte, including padding. Do not infer native wire
 * colors solely from the API's copy format. */
static int dump_small(FILE *f,HBITMAP b,const BITMAP *bm)
{
    unsigned char data[256];
    unsigned long bytes=(unsigned long)bm->bmWidthBytes*H*4UL;
    long got;
    unsigned i;
    if(bytes>sizeof(data)-16u || bytes==0) {
        fprintf(f,"small byte dump refused: expected=%lu\n",bytes);
        return 0;
    }
    memset(data,0xA5,sizeof(data));
    fflush(f);
    got=GetBitmapBits(b,(long)bytes,(LPSTR)data);
    fprintf(f,"GetBitmapBits requested=%lu returned=%ld\n",bytes,got);
    for(i=0;i<bytes;++i)
        fprintf(f,"%s%02X%s",i%16u==0u?"raw: ":"",
                (unsigned)data[i],i%16u==15u || i+1u==bytes?"\n":" ");
    for(i=(unsigned)bytes;i<sizeof(data);++i)
        if(data[i]!=0xA5u) {
            fprintf(f,"ERROR buffer guard at %u\n",i);
            return 0;
        }
    return got==(long)bytes;
}

static int probe_small(FILE *f,HDC dc,HBITMAP b,const BITMAP *bm)
{
    HBITMAP old;
    int ok;
    fputs("SMALL BEGIN\n",f); fflush(f);
    old=SelectObject(dc,b);
    if(!old) {fputs("ERROR select small\n",f); return -1;}
    ok=PatBlt(dc,0,0,W,H,BLACKNESS)!=0;
    if(!draw_rows(f,dc,0,H)) ok=0;
    if(!read_rows(f,dc,0,0,H)) ok=0;
    if(!SelectObject(dc,old)) {
        fputs("ERROR deselect small\n",f); return -1;
    }
    if(!dump_small(f,b,bm)) ok=0;
    fprintf(f,"SMALL %s\n",ok?"PASS":"FAIL"); fflush(f);
    return ok;
}

static int probe_huge(FILE *f,HDC screen,HDC dst,HBITMAP small,const BITMAP *sbm)
{
    static const unsigned rows[]={0,203,407,477};
    HDC src=0;
    HBITMAP b=0,old=0,old_dst=0;
    BITMAP bm;
    unsigned i;
    int ok=0;
    fputs("HUGE BEGIN 640x480\n",f); fflush(f);
    src=CreateCompatibleDC(screen);
    b=CreateCompatibleBitmap(screen,640,480);
    if(!src || !b) {fputs("ERROR huge allocate\n",f); goto done;}
    if(!describe(f,b,640,480,&bm)) {fputs("ERROR huge layout\n",f); goto done;}
    old=SelectObject(src,b);
    if(!old) {fputs("ERROR select huge\n",f); goto done;}
    if(!PatBlt(src,0,0,640,480,BLACKNESS)) {
        fputs("ERROR huge clear\n",f); goto done;
    }
    ok=1;
    for(i=0;i<sizeof(rows)/sizeof(rows[0]);++i) {
        fprintf(f,"HUGE rows %u..%u\n",rows[i],rows[i]+2u); fflush(f);
        if(!draw_rows(f,src,rows[i],H)) ok=0;
        if(!read_rows(f,src,rows[i],rows[i],H)) ok=0;
        old_dst=SelectObject(dst,small);
        if(!old_dst) {fputs("ERROR select crop\n",f); ok=0; goto done;}
        if(!BitBlt(dst,0,0,W,H,src,0,rows[i],SRCCOPY)) {
            fputs("ERROR crop BitBlt\n",f); ok=0;
        }
        if(!read_rows(f,dst,0,rows[i],H)) ok=0;
        if(!SelectObject(dst,old_dst)) {
            fputs("ERROR deselect crop\n",f); ok=0; goto done;
        }
        old_dst=0;
        if(!dump_small(f,small,sbm)) ok=0;
    }
done:
    if(old_dst && !SelectObject(dst,old_dst)) ok=0;
    if(old && !SelectObject(src,old)) ok=0;
    /* Destroy DC before object, also safe on failed deselection. */
    if(src && !DeleteDC(src)) ok=0;
    if(b && !DeleteObject(b)) ok=0;
    fprintf(f,"HUGE %s\n",ok?"PASS":"FAIL"); fflush(f);
    return ok;
}

int PASCAL WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR line,int command)
{
    FILE *f;
    HDC screen=0,dc=0;
    HBITMAP b=0;
    BITMAP bm;
    char driver[80];
    int planes,bits,ok=0,close_ok,small_result;
    unsigned i;
    (void)instance; (void)previous; (void)line; (void)command;
    f=fopen(REPORT,"wt");
    if(!f) {
        MessageBox(0,"Cannot create " REPORT,"PALVGA v0140",MB_OK|MB_ICONSTOP);
        return 2;
    }
    fputs("PALVGA BUILD v0140\nPublic GDI API reference, no private DDI inspection.\n",f);
    GetPrivateProfileString("boot","display.drv","(unknown)",driver,
                            sizeof(driver),"SYSTEM.INI");
    fprintf(f,"display.drv=%s winflags=%08lX\n",driver,(unsigned long)GetWinFlags());
    fflush(f);
    screen=GetDC(0);
    if(!screen) {fputs("ERROR screen DC\n",f); goto done;}
    planes=GetDeviceCaps(screen,PLANES); bits=GetDeviceCaps(screen,BITSPIXEL);
    fprintf(f,"caps width=%d height=%d planes=%d bits=%d colors=%d raster=%04X\n",
            GetDeviceCaps(screen,HORZRES),GetDeviceCaps(screen,VERTRES),
            planes,bits,GetDeviceCaps(screen,NUMCOLORS),
            (unsigned)GetDeviceCaps(screen,RASTERCAPS));
    if(planes!=4 || bits!=1) {
        fputs("REFUSED: expected display 1 bit x 4 planes\n",f); goto done;
    }
    for(i=0;i<16u;++i)
        fprintf(f,"color %02u request=%06lX nearest=%08lX\n",i,
                (unsigned long)colors[i],
                (unsigned long)GetNearestColor(screen,colors[i]));
    dc=CreateCompatibleDC(screen);
    b=CreateCompatibleBitmap(screen,W,H);
    if(!dc || !b) {fputs("ERROR small allocate\n",f); goto done;}
    if(!describe(f,b,W,H,&bm)) {fputs("ERROR small layout\n",f); goto done;}
    small_result=probe_small(f,dc,b,&bm);
    ok=small_result==1;
    /* A color mismatch or short copy is useful evidence, not a reason
     * to discard the huge observations. Only unsafe selection aborts. */
    if(small_result>=0 && !probe_huge(f,screen,dc,b,&bm)) ok=0;
done:
    if(dc && !DeleteDC(dc)) ok=0;
    if(b && !DeleteObject(b)) ok=0;
    if(screen && !ReleaseDC(0,screen)) ok=0;
    fprintf(f,"RESULT %s\n",ok?"PASS":"INCOMPLETE/DIFFERENT");
    close_ok=!ferror(f);
    if(fclose(f)!=0) close_ok=0;
    MessageBox(0,close_ok?"Report saved to " REPORT:
               "Report write failed","PALVGA v0140",MB_OK);
    return ok && close_ok?0:1;
}
