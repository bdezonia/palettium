/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_grab_calls.h"

/* One viewer, one registered context. No dereference of foreign pointers. */
static PAL_GrabView *active;

void pal_grab_bind(PAL_GrabView *view)
{
    if(!active || !active->busy) active=view;
}

static PAL_GrabView *lookup(PAL_GrabContext p)
{
    return active && p==(PAL_GrabContext)active->prefix && !active->busy ? active : 0;
}

static WORD draw(PAL_GrabView *v,int update)
{
    unsigned version;
    int phase;
    PAL_GrabRegion r;
    if(!v || (update && v->wanted==v->shown) ||
       !pal_grab_region(v->prefix,sizeof(v->prefix),v->vm,v->height_rows,&r)) return 0;
    version=v->wanted;
    phase=update?v->wanted_phase:v->phase;
    v->busy=1;
    v->rows=pal_grab_paint((HDC)r.dc,r.x,r.y,v->frame,r.first,r.count,
                           phase,phase,v->work);
    v->busy=0;
    if(v->rows!=(int)r.count) return 0;
    /* A timer tick during a GDI call must still be pending on return. */
    if(update) {
        v->phase=phase;
        v->shown=version;
    }
    return 1;
}

WORD FAR PASCAL __export PaintScreen(PAL_GrabContext p)
{
    return draw(lookup(p),0);
}

WORD FAR PASCAL __export GetDisplayUpd(PAL_GrabContext p,WORD a,WORD b,WORD c)
{
    PAL_GrabView *v=lookup(p);
    PAL_GrabRegion region;
    (void)a; (void)b; (void)c;
    return v && v->wanted!=v->shown &&
           pal_grab_region(v->prefix,sizeof(v->prefix),v->vm,v->height_rows,&region);
}

WORD FAR PASCAL __export UpdateScreen(PAL_GrabContext p,WORD a,WORD b,WORD c)
{
    (void)a; (void)b; (void)c;
    return draw(lookup(p),1);
}
