#include <stdio.h>
#include <string.h>
#include "pal_bitmap.h"

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; \
} } while (0)

/* Compare both traversal directions and arbitrary jumps to independent
 * division/remainder oracle, including inter-selector padding. */
static int test_address_windows(void)
{
    static const unsigned strides[]={474,640,1024,128,300};
    static const unsigned heights[]={247,480,1024,1024,300};
    PAL_BITMAP16 b;
    PAL_BitmapAddress a, other;
    unsigned i, pass, scans, inc;
    unsigned long total, payload, n, k, pos, changes, expected_changes;
    PAL_U32 prev;
    PAL_U16 sel, off, sel2, off2;
    unsigned long comparisons=0;
    for(i=0;i<sizeof(strides)/sizeof(strides[0]);++i) {
        memset(&b,0,sizeof(b));
        b.bmWidth=(PAL_S16)(i==3?strides[i]*8u:strides[i]);
        b.bmHeight=(PAL_S16)heights[i];
        b.bmWidthBytes=(PAL_S16)strides[i];
        b.bmPlanes=1; b.bmBitsPixel=(unsigned char)(i==3?1:8);
        b.bmBits=0x12340000UL;
        total=(unsigned long)strides[i]*heights[i];
        scans=(unsigned)(65536UL/strides[i]);
        payload=(unsigned long)scans*strides[i];
        inc=i==4?16u:8u;
        b.bmSegmentIndex=(PAL_S16)inc;
        b.bmScanSegment=(PAL_S16)scans;
        b.bmFillBytes=(PAL_S16)(65536UL-payload);
        b.bmWidthPlanes=total;
        CHECK(pal_ddi_bitmap_address_init(&other,&b));
        for(pass=0;pass<3u;++pass) {
            CHECK(pal_ddi_bitmap_address_init(&a,&b));
            CHECK(a.window_start==0 && a.window_selector==0x1234u);
            changes=expected_changes=0; prev=0;
            n=pass==2?10000UL:total;
            for(k=0;k<n;++k) {
                pos=pass==0?k:pass==1?total-1UL-k:
                    (k*65537UL+12345UL)%total;
                if(pos/payload*payload!=prev) ++expected_changes;
                prev=a.window_start;
                CHECK(pal_ddi_bitmap_address(&a,pos,&sel,&off));
                if(a.window_start!=prev) ++changes;
                prev=a.window_start;
                CHECK(sel==0x1234UL+(pos/payload)*inc);
                CHECK(off==pos%payload);
                CHECK(a.window_start==(pos/payload)*payload);
                CHECK(a.window_selector==sel);
                ++comparisons;
                /* Different operands retain independent windows. */
                if(k%4096UL==0) {
                    CHECK(pal_ddi_bitmap_address(&other,total-1UL-pos,&sel2,&off2));
                    CHECK(sel2==0x1234UL+((total-1UL-pos)/payload)*inc);
                    CHECK(off2==(total-1UL-pos)%payload);
                    CHECK(a.window_start==prev && a.window_selector==sel);
                }
            }
            CHECK(changes==expected_changes);
            if(pass==0) CHECK(changes==(total-1UL)/payload);
            if(pass==1) CHECK(changes==(total-1UL)/payload+1UL);
            CHECK(!pal_ddi_bitmap_address(&a,total,&sel,&off));
            CHECK(!pal_ddi_bitmap_address(&a,0xffffffffUL,&sel,&off));
            CHECK(!pal_ddi_bitmap_address(&a,0,0,&off));
            CHECK(!pal_ddi_bitmap_address(&a,0,&sel,0));
            CHECK(a.window_start==prev);
        }
    }
    /* Rebinding the same context to a small nonzero-offset bitmap. */
    memset(&b,0,sizeof(b));
    b.bmWidth=32; b.bmHeight=16; b.bmWidthBytes=32;
    b.bmPlanes=1; b.bmBitsPixel=8; b.bmBits=0x2345fe00UL;
    b.bmWidthPlanes=512;
    CHECK(pal_ddi_bitmap_address_init(&a,&b));
    CHECK(pal_ddi_bitmap_address(&a,511UL,&sel,&off));
    CHECK(sel==0x2345u && off==65535u);
    CHECK(a.window_start==0 && a.window_selector==0x2345u);
    printf("PASS: %lu huge-bitmap cached address comparisons, both directions and jumps\n",comparisons);
    return 0;
}

int main(void)
{
    PAL_BITMAP16 b;
    PAL_PDEVICE pd;
    PAL_BitmapAddress a;
    PAL_U16 seg, off;
    CHECK(pal_ddi_bitmap_layout_ok());
    memset(&b, 0, sizeof(b));
    b.bmWidth = 32;
    b.bmHeight = 16;
    b.bmWidthBytes = 32;
    b.bmPlanes = 1;
    b.bmBitsPixel = 8;
    b.bmBits = 0x12340000UL; /* symbolic Win16 segmented address */
    b.bmWidthPlanes = 512;
    CHECK(pal_ddi_memory_bitmap_ok(&b));
    CHECK(pal_ddi_target_kind(0, &b, 0) == PAL_TARGET_MEMORY);
    b.bmBits = 0x00000020UL;
    CHECK(!pal_ddi_memory_bitmap_ok(&b));
    b.bmBits = 0x00030020UL;
    CHECK(!pal_ddi_memory_bitmap_ok(&b));
    b.bmBits = 0x1234fe00UL; /* last byte is exactly ffff */
    CHECK(pal_ddi_memory_bitmap_ok(&b));
    ++b.bmBits;
    CHECK(!pal_ddi_memory_bitmap_ok(&b));
    b.bmBits = 0x12340000UL;
    b.bmType = 1;
    CHECK(!pal_ddi_memory_bitmap_ok(&b));
    b.bmType = 0;
    b.bmBitsPixel = 4;
    CHECK(!pal_ddi_memory_bitmap_ok(&b));
    b.bmBitsPixel = 8;
    b.bmWidthPlanes = 511;
    CHECK(!pal_ddi_memory_bitmap_ok(&b));
    b.bmWidthPlanes = 512;
    b.bmHeight = 3000;
    b.bmWidthPlanes = 96000;
    CHECK(!pal_ddi_memory_bitmap_ok(&b));
    b.bmHeight = 16;
    b.bmWidthPlanes = 512;
    /* Actual GDI startup bitmap headers from v0059. */
    b.bmWidth = 36; b.bmHeight = 18; b.bmWidthBytes = 36;
    b.bmBits = 0x062f0020UL; b.bmWidthPlanes = 648;
    b.bmScanSegment = 0x071c; b.bmFillBytes = 16;
    CHECK(pal_ddi_memory_bitmap_ok(&b));
    b.bmWidth = 13; b.bmHeight = 14; b.bmWidthBytes = 2;
    b.bmBitsPixel = 1; b.bmWidthPlanes = 28;
    b.bmScanSegment = 0x8000; b.bmFillBytes = 0;
    CHECK(pal_ddi_memory_bitmap_ok(&b));
    b.bmSegmentIndex = 8;
    CHECK(!pal_ddi_memory_bitmap_ok(&b));
    b.bmSegmentIndex = 0; b.bmBits = 0x062ffff0UL;
    CHECK(!pal_ddi_memory_bitmap_ok(&b));
    /* Paint-sized color canvases: classify without accessing pixel memory. */
    memset(&b, 0, sizeof(b));
    b.bmWidth=256; b.bmHeight=255; b.bmWidthBytes=256;
    b.bmPlanes=1; b.bmBitsPixel=8; b.bmBits=0x12340000UL;
    b.bmWidthPlanes=65280UL;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_OK);
    b.bmHeight=256; b.bmWidthPlanes=65536UL;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_OK);
    CHECK(pal_ddi_bitmap_address_init(&a,&b));
    CHECK(pal_ddi_bitmap_address(&a,65535UL,&seg,&off));
    CHECK(seg==0x1234u && off==65535u);
    CHECK(!pal_ddi_bitmap_address(&a,65536UL,&seg,&off));
    b.bmHeight=257; b.bmWidthPlanes=65792UL;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_TOO_LARGE);
    b.bmSegmentIndex=8; b.bmScanSegment=256; b.bmFillBytes=0;
    CHECK(pal_ddi_bitmap_address_init(&a,&b));
    CHECK(pal_ddi_bitmap_address(&a,65535UL,&seg,&off));
    CHECK(seg==0x1234u && off==65535u);
    CHECK(pal_ddi_bitmap_address(&a,65536UL,&seg,&off));
    CHECK(seg==0x123cu && off==0u);
    CHECK(pal_ddi_bitmap_address(&a,65791UL,&seg,&off));
    CHECK(seg==0x123cu && off==255u);
    CHECK(!pal_ddi_bitmap_address(&a,65792UL,&seg,&off));
    b.bmSegmentIndex=0;
    b.bmWidth=640; b.bmHeight=480; b.bmWidthBytes=640;
    b.bmWidthPlanes=307200UL;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_TOO_LARGE);
    b.bmSegmentIndex=8; b.bmScanSegment=102; b.bmFillBytes=256;
    CHECK(pal_ddi_bitmap_address_init(&a,&b));
    CHECK(a.segment_bytes==65280UL);
    CHECK(pal_ddi_bitmap_address(&a,65279UL,&seg,&off));
    CHECK(seg==0x1234u && off==65279u);
    CHECK(pal_ddi_bitmap_address(&a,65280UL,&seg,&off));
    CHECK(seg==0x123cu && off==0u);
    CHECK(pal_ddi_bitmap_address(&a,307199UL,&seg,&off));
    CHECK(seg==0x1254u && off==46079u);
    CHECK(!pal_ddi_bitmap_address(&a,307200UL,&seg,&off));
    b.bmFillBytes=255;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_SEGMENTED);
    b.bmFillBytes=256; b.bmScanSegment=0;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_SEGMENTED);
    b.bmScanSegment=103;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_SEGMENTED);
    b.bmScanSegment=102; b.bmBits=0x12340002UL;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_SEGMENTED);
    b.bmBits=0xffef0000UL;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_SELECTOR_WRAP);
    b.bmBits=0x12340000UL; b.bmSegmentIndex=1;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_SEGMENTED);
    b.bmSegmentIndex=0;
    b.bmWidth=320; b.bmHeight=200; b.bmWidthBytes=320;
    b.bmWidthPlanes=64000UL;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_OK);
    b.bmBits=0x12340601UL;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_SEGMENT_WRAP);
    b.bmBits=0x12340600UL;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_OK);
    b.bmSegmentIndex=8;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_SEGMENTED);
    b.bmSegmentIndex=0; --b.bmWidthPlanes;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_BAD_PLANE_BYTES);
    b.bmWidthBytes=319;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_BAD_STRIDE);
    b.bmBits=0;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_BAD_SELECTOR);
    b.bmBitsPixel=4;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_BAD_FORMAT);
    b.bmWidth=0;
    CHECK(pal_ddi_memory_bitmap_reason(&b)==PAL_BMP_BAD_GEOMETRY);
    CHECK(pal_ddi_memory_bitmap_reason(0)==PAL_BMP_BAD_LAYOUT);
    CHECK(pal_pd_prepare(&pd, 640, 480, 640));
    CHECK(pal_ddi_target_kind(PAL_PD_DISPLAY_TYPE, 0, &pd) == PAL_TARGET_SCREEN);
    CHECK(pal_ddi_target_kind(1, 0, &pd) == PAL_TARGET_INVALID);
    CHECK(pal_ddi_target_kind(2, 0, &pd) == PAL_TARGET_INVALID);
    CHECK(pal_ddi_target_kind(0, 0, &pd) == PAL_TARGET_INVALID);
    pd.magic = 0;
    CHECK(pal_ddi_target_kind(PAL_PD_DISPLAY_TYPE, 0, &pd) == PAL_TARGET_INVALID);
    CHECK(test_address_windows()==0);
    puts("PASS: Win31 32-byte BITMAP ABI, memory/screen discriminator, safe rejection");
    return 0;
}
