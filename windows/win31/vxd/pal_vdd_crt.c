/* SPDX-License-Identifier: Apache-2.0 */
/* Tiny freestanding resident byte primitives for nodefaultlibs VDD.
 * No heap, segmented runtime, Win16 import or compiler-library call.
 * Volatile byte loops prevent implicit recursive library lowering.
 * C callers must supply valid ordinary resident RAM, not aperture/MMIO. */
/* Match the declarations seen by callers. Watcom's string library uses
 * the register ABI (memcpy_, etc.) even in -ecc translation units.
 * The VMM/assembly bridges still require the separate -ecc C ABI. */
#include <string.h>
#if defined(__WATCOMC__) && defined(__386__)
#define PAL_CRT_CALL __watcall
#else
#define PAL_CRT_CALL
#endif
void * PAL_CRT_CALL memcpy(void *dst,const void *src,size_t n)
{
    volatile unsigned char *d=dst;
    const volatile unsigned char *s=src;
    while(n--) *d++=*s++;
    return dst;
}
void * PAL_CRT_CALL memset(void *dst,int v,size_t n)
{
    volatile unsigned char *d=dst;
    while(n--) *d++=(unsigned char)v;
    return dst;
}
void * PAL_CRT_CALL memmove(void *dst,const void *src,size_t n)
{
    volatile unsigned char *d=dst;
    const volatile unsigned char *s=src;
    /* Actual VDD is a flat 32-bit address model. Avoid relational
     * comparisons of pointers to unrelated objects. */
    if((unsigned long)d>(unsigned long)s &&
       (unsigned long)d-(unsigned long)s<n) {
        d+=n; s+=n;
        while(n--) *--d=*--s;
    } else while(n--) *d++=*s++;
    return dst;
}
int PAL_CRT_CALL memcmp(const void *a,const void *b,size_t n)
{
    const volatile unsigned char *p=a,*q=b;
    unsigned char x,y;
    while(n--) {
        x=*p++; y=*q++;
        if(x!=y) return (int)x-(int)y;
    }
    return 0;
}
