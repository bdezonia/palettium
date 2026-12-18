/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_v86_byte.h"
#include <limits.h>

typedef struct Decode {
    const RG_V86Frame *frame;
    RG_V86Fetch fetch;
    void *cookie;
    unsigned n;
    RG_V86Decode error;
} Decode;

static unsigned next(Decode *d)
{
    rg_u8 v=0;
    rg_offset linear;
    if(d->error!=RG_V86_DECODE_OK) return 0;
    /* Reject even an instruction ending exactly on the IP wrap. */
    if(d->n>=15u || d->frame->ip+d->n>=0xffffUL) {
        d->error=RG_V86_DECODE_UNSUPPORTED; return 0;
    }
    linear=(rg_offset)d->frame->seg[RG_V86_CS]*16UL+d->frame->ip+d->n;
    if(linear>=0x100000UL || !d->fetch(d->cookie,linear,&v)) {
        d->error=RG_V86_DECODE_FETCH; return 0;
    }
    ++d->n; return v;
}
static unsigned word(Decode *d)
{
    unsigned low=next(d),high=next(d);
    return low|(high<<8);
}
static unsigned segment(unsigned opcode)
{
    switch(opcode) {
    case 0x26: return RG_V86_ES;
    case 0x2e: return RG_V86_CS;
    case 0x36: return RG_V86_SS;
    case 0x3e: return RG_V86_DS;
    case 0x64: return RG_V86_FS;
    case 0x65: return RG_V86_GS;
    default: return 6u;
    }
}
RG_V86Decode rg_v86_byte_decode(const RG_V86Frame *f,RG_V86Fetch fetch,
                               void *cookie,RG_V86Byte *out)
{
    Decode d;
    RG_V86Byte b;
    unsigned op,override,seg,modrm,mod,rm,disp;
#if ULONG_MAX > 0xffffffffUL || UINT_MAX > 0xffffU
    unsigned i;
#endif
    unsigned long off=0;
    /* TF and RF are not reproduced by the first completion boundary.
     * VM must be set. No high native-state bits may disappear. */
    if(!f || !fetch || !out || f->ip>0xffffUL ||
       !(f->flags&0x20000UL) ||
       (f->flags&0x10100UL)) return RG_V86_DECODE_FRAME;
#if ULONG_MAX > 0xffffffffUL
    if(f->flags>0xffffffffUL) return RG_V86_DECODE_FRAME;
    for(i=0;i<8u;++i) if(f->gpr[i]>0xffffffffUL) return RG_V86_DECODE_FRAME;
#endif
#if UINT_MAX > 0xffffU
    for(i=0;i<6u;++i) if(f->seg[i]>0xffffUL) return RG_V86_DECODE_FRAME;
#endif
    d.frame=f; d.fetch=fetch; d.cookie=cookie; d.n=0; d.error=RG_V86_DECODE_OK;
    op=next(&d); override=segment(op);
    if(override<6u) op=next(&d);
    seg=RG_V86_DS; b.reg=0; b.value=0;
    if(d.error!=RG_V86_DECODE_OK) return d.error;
    if(op==0xa0u || op==0xa2u) {
        off=word(&d); b.writing=(op==0xa2u);
    } else if(op==0x88u || op==0x8au || op==0xc6u) {
        modrm=next(&d); mod=modrm>>6; rm=modrm&7u;
        if(d.error!=RG_V86_DECODE_OK) return d.error;
        b.reg=(modrm>>3)&7u;
        if(mod==3u || (op==0xc6u && b.reg!=0u)) return RG_V86_DECODE_UNSUPPORTED;
        b.writing=(op!=0x8au);
        /* Address arithmetic is modulo 2^16, independent of host int size. */
        switch(rm) {
        case 0: off=(f->gpr[RG_V86_BX]&0xffffUL)+(f->gpr[RG_V86_SI]&0xffffUL); break;
        case 1: off=(f->gpr[RG_V86_BX]&0xffffUL)+(f->gpr[RG_V86_DI]&0xffffUL); break;
        case 2: off=(f->gpr[RG_V86_BP]&0xffffUL)+(f->gpr[RG_V86_SI]&0xffffUL); seg=RG_V86_SS; break;
        case 3: off=(f->gpr[RG_V86_BP]&0xffffUL)+(f->gpr[RG_V86_DI]&0xffffUL); seg=RG_V86_SS; break;
        case 4: off=f->gpr[RG_V86_SI]&0xffffUL; break;
        case 5: off=f->gpr[RG_V86_DI]&0xffffUL; break;
        case 6:
            if(mod==0u) off=word(&d);
            else { off=f->gpr[RG_V86_BP]&0xffffUL; seg=RG_V86_SS; }
            break;
        default: off=f->gpr[RG_V86_BX]&0xffffUL; break;
        }
        if(mod==1u) {
            disp=next(&d);
            off+=disp;
            if(disp&0x80u) off+=0xff00UL;
        } else if(mod==2u) off+=word(&d);
        if(op==0xc6u) b.value=(rg_u8)next(&d);
    } else return RG_V86_DECODE_UNSUPPORTED;
    if(d.error!=RG_V86_DECODE_OK) return d.error;
    if(override<6u) seg=override;
    b.address=(rg_offset)f->seg[seg]*16UL+(off&0xffffUL);
    if(b.address>=0x100000UL) return RG_V86_DECODE_UNSUPPORTED;
    if(b.writing && op!=0xc6u)
        b.value=(rg_u8)(f->gpr[b.reg&3u]>>((b.reg&4u)?8u:0u));
    b.length=d.n;
    *out=b;
    return RG_V86_DECODE_OK;
}

void rg_v86_byte_retire(RG_V86Frame *f,const RG_V86Byte *b,rg_u8 value)
{
    if(!b->writing) {
        unsigned r=b->reg&3u,shift=(b->reg&4u)?8u:0u;
        f->gpr[r]=(f->gpr[r]&~(0xffUL<<shift))|((unsigned long)value<<shift);
    }
    f->ip+=b->length;
}
