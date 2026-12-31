/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_runtime.h"
#include "pal_vdd_ingress.h"

static int same(RG_VideoVmRef a,RG_VideoVmRef b)
{
    return a.handle==b.handle && a.generation==b.generation;
}
static int lost(PAL_VddSession *s)
{
    /* VMM mutation can precede an error return. Never recycle this RAM. */
    s->config.text_page->failed=1;
    s->runtime->failed=1;
    return 0;
}
static int stable(PAL_VddSession *s,PAL_TextLease *l)
{
    PAL_Win31VddRuntime *r=s->runtime;
    return !l->failed && !r->failed && l->handle && l->ram &&
           pal_win31_vdd_session_find(s,l->ref) && !pal_vdd_sched_reentry() &&
           pal_win31_vdd_roster_matches(&r->fence,pal_vdd_sched_current()) &&
           s->config.vm_high(l->ref.handle)==l->high && l->frame(l->ram)==l->pfn;
}
/* Only B8 may change. Verify the guest high alias and, while current,
 * the low alias too. Neither address is a physical VGA grant. */
static int aliases(PAL_TextLease *l,unsigned long want)
{
    unsigned long ptes[32],vm=l->ref.handle;
    unsigned i;
    for(;;) {
        for(i=0;i<32;++i) ptes[i]=0xffffffffUL;
        if(!pal_vdd_os_v86_ptes(vm,ptes)) return 0;
        for(i=0;i<32;++i) {
            if(i==24 && want) {
                if((ptes[i]&0xfffff007UL)!=want) return 0;
            } else if(ptes[i]&7UL) return 0;
        }
        if(!vm || vm!=pal_vdd_sched_current()) return 1;
        vm=0;
    }
}
int pal_text_reserve(PAL_VddSession *s,RG_VideoVmRef ref)
{
    PAL_TextLease *l=s->config.text_page;
    PAL_Win31PageServices *a=&s->runtime->config.allocation;
    if(!l) return 1;
    if(l->busy || l->failed || l->handle || !pal_win31_vdd_session_lookup(s,ref)) return 0;
    l->ref=ref;
    l->high=s->config.vm_high(ref.handle);
    if(l->high<0x100000UL || l->high>0xffefffffUL || (l->high&4095UL)) return 0;
    l->ram=0;
    l->handle=a->allocate(a->cookie,1,&l->ram);
    if(!l->handle) return 0;
    /* Never expose or release the VMM's shared NUL handle as our own. */
    if(l->handle==l->nul()) return lost(s);
    if(!l->ram || !(l->pfn=l->frame(l->ram)) || (l->pfn&4095UL) ||
       l->pfn<0x100000UL || l->pfn>=0xfffff000UL) return 0;
    return 1;
}
int pal_text_map(void *cookie,RG_VideoVmRef ref)
{
    PAL_VddSession *s=cookie;
    PAL_TextLease *l=s->config.text_page;
    const PAL_VddIngress *in=pal_win31_vdd_ingress_current();
    if(!l || l->busy || l->open || !same(l->ref,ref) ||
       in->kind!=PAL_VDD_INGRESS_PAGE || in->a!=ref.handle || in->b!=0xb8UL ||
       pal_vdd_sched_current()!=ref.handle || !stable(s,l) || !aliases(l,0)) return 0;
    l->busy=1;
    if(!pal_win31_vdd_text_export(s,ref,&l->base,l->ram) || !stable(s,l))
        return lost(s);
    l->linked=1;
    if(!l->map(l->handle,ref.handle) || !stable(s,l) ||
       !aliases(l,l->pfn|7UL) || pal_vdd_sched_current()!=ref.handle)
        return lost(s);
    l->open=1; l->busy=0;
    return 1;
}
int pal_text_close(PAL_VddSession *s)
{
    PAL_TextLease *l=s->config.text_page;
    if(!l) return 1;
    if(l->failed || l->busy) return 0;
    if(!l->open) return 1;
    l->busy=1;
    if(!stable(s,l) || !aliases(l,l->pfn|7UL) || !l->close(l->ref.handle) ||
       !stable(s,l) || !aliases(l,0) ||
       !pal_win31_vdd_text_commit(s,l->ref,&l->base,l->ram)) return lost(s);
    l->base.ref.handle=l->base.ref.generation=0;
    l->open=l->busy=0;
    return 1;
}
int pal_text_detach(PAL_VddSession *s,RG_VideoVmRef ref)
{
    PAL_TextLease *l=s->config.text_page;
    PAL_VddGuestRecord *g;
    unsigned long nul,pte;
    const PAL_VddIngress *in=pal_win31_vdd_ingress_current();
    if(!l || !l->handle) return 1;
    g=pal_win31_vdd_session_find(s,ref);
    if(in->kind!=PAL_VDD_INGRESS_CONTROL || in->a!=PAL_VM_NOT_EXECUTABLE ||
       in->b!=ref.handle || in->poisoned ||
       l->busy || l->failed || l->open || !same(l->ref,ref) || !g ||
       g->storage.entry.state!=RG_VM_STOPPED) return 0;
    l->busy=1;
    /* Closing access bits alone does not remove the VMM reference.
     * Replace it only after execution has ceased, as in PALRET. */
    if(l->linked) {
        if(!stable(s,l) || !aliases(l,0) || !(nul=l->nul()) || nul==l->handle ||
           !l->map(nul,ref.handle) || !stable(s,l) ||
           !pal_win31_v86_pte(s->runtime->config.client,l->high+0xb8000UL,&pte) ||
           !(pte&1UL) || (pte&0xfffff000UL)==l->pfn ||
           !aliases(l,pte&0xfffff007UL) || !l->close(ref.handle) ||
           !stable(s,l) || !aliases(l,0)) return lost(s);
        l->linked=0;
    }
    l->busy=0;
    return 1;
}

/* Match the observed PALRET sequence. An absent stop notification must
 * never cause a late remap during Destroy_VM. A never-mapped lease can
 * be freed directly, including after a vetoed VM_Init. */
int pal_text_release(PAL_VddSession *s,RG_VideoVmRef ref)
{
    PAL_TextLease *l=s->config.text_page;
    PAL_Win31PageServices *a=&s->runtime->config.allocation;
    PAL_VddGuestRecord *g;
    const PAL_VddIngress *in=pal_win31_vdd_ingress_current();
    if(!l || !l->handle) return 1;
    g=pal_win31_vdd_session_find(s,ref);
    if(!g || !same(l->ref,ref) || g->storage.entry.state!=RG_VM_STOPPED ||
       in->kind!=PAL_VDD_INGRESS_CONTROL || in->a!=PAL_VM_DESTROY ||
       in->b!=ref.handle || in->poisoned || l->busy || l->failed ||
       l->open || l->linked) return 0;
    l->busy=1;
    if(!a->release(a->cookie,l->handle)) return lost(s);
    l->ram=0; l->handle=l->pfn=l->high=0;
    l->ref.handle=l->ref.generation=0; l->busy=0;
    return 1;
}
