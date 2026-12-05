#include "pal_ddi_output.h"

int pal_ddi_output_resolved(RG_Device *d,unsigned style,unsigned n,
    const PAL_POINT16 *pt,const RG_Rect *clip,const RG_Pen *pen,
    const RG_Brush *brush,unsigned rop2,unsigned bgmode,
    PAL_OutputExcludeFn exclude)
{
    RG_Rect r;
    unsigned i;
    if(!d || !pt || n<2u || n>16384u ||
       (style!=4u && style!=6u && style!=18u) ||
       (style==6u && n!=2u) || rop2<1u || rop2>16u ||
       bgmode<1u || bgmode>2u ||
       (clip && (clip->left>clip->right || clip->top>clip->bottom))) return 0;
    if(style==4u) {
        /* Check every span before cursor exclusion or writes. */
        for(i=1u;i<n;++i) if(pt[i].x>pt[i].y) return 0;
        if(exclude) for(i=1u;i<n;++i)
            exclude(d,pt[i].x,pt[0].y,pt[i].y,(long)pt[0].y+1L,clip);
        for(i=1u;i<n;++i)
            if(!rg_gdi_output_scanline(d,pt[0].y,pt[i].x,pt[i].y,clip,
                                      pen,brush,rop2,bgmode)) return 0;
        return 1;
    }
    if(style==18u) {
        if(exclude) {
            long l=pt[0].x,t=pt[0].y,rgt=l,btm=t;
            for(i=1u;i<n;++i) {
                if(pt[i].x<l) l=pt[i].x;
                if(pt[i].x>rgt) rgt=pt[i].x;
                if(pt[i].y<t) t=pt[i].y;
                if(pt[i].y>btm) btm=pt[i].y;
            }
            exclude(d,l,t,rgt+1L,btm+1L,clip);
        }
        for(i=1u;i<n;++i)
            if(!rg_gdi_output_segment(d,pt[i-1u].x,pt[i-1u].y,
                   pt[i].x,pt[i].y,clip,pen,rop2)) return 0;
        return 1;
    }
    r.left=pt[0].x; r.top=pt[0].y; r.right=pt[1].x; r.bottom=pt[1].y;
    if(exclude) exclude(d,r.left,r.top,r.right,r.bottom,clip);
    return rg_gdi_output_rectangle(d,r,clip,pen,brush,rop2,bgmode);
}
