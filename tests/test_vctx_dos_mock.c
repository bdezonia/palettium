/* SPDX-License-Identifier: Apache-2.0 */
/* Host orchestration double. This is not a hardware/BIOS emulator. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "dos.h"
#include "conio.h"
#include "vga_planes.h"

static unsigned char seq[8],gc[9],crtc[64],attr[24],dac[768];
static unsigned char planes[4][4UL*65536UL],latches[4],page_text[4000];
static unsigned char rows=24;
static unsigned si,gi,ci,ai,phase,di,mask,misc,feature;
static unsigned dac_read,reset_count,replay_target,replay_armed,inventory_reads;
static unsigned char pending[3];
static unsigned mode=3,shape=0x0607,pos=0x0a11,initialized,mode_sets,dumps,bank,pages=1,key,herc;
static unsigned qual_key,mode_control,status_reads,board_et;
static unsigned pack_budget,reset_probe;
static unsigned long pack_accesses;
static void count_aperture(void)
{ if(pack_budget) assert(++pack_accesses<=15360UL); }

static int fault(const char *name) { return getenv(name)!=NULL; }
static unsigned char text_value(unsigned i) { return (unsigned char)(i*13u+7u); }
static void init_mode(unsigned m)
{
    unsigned i;
    memset(seq,0,sizeof(seq)); memset(gc,0,sizeof(gc));
    memset(crtc,0,sizeof(crtc)); memset(attr,0,sizeof(attr));
    memset(planes,0,sizeof(planes)); memset(latches,0,sizeof(latches));
    mode=m; dumps=0; reset_count=0; replay_target=0; replay_armed=0; dac_read=0; key=0; herc=0; bank=0; qual_key=0; mode_control=0; status_reads=0; seq[0]=3; seq[1]=1; seq[2]=15;
    if(reset_probe) {
        crtc[0x34]=8; seq[7]=0xfc;
        if(fault("PAL_AC17_NONZERO")) attr[23]=1;
        if(fault("PAL_RESET_CR3F")) crtc[0x3f]=1;
        qual_key=1;
    }
    seq[4]=(m==3?2:m==0x12?6:14);
    gc[5]=(m==3?0x10:m==0x12?0:0x40);
    gc[6]=(m==3?0x0e:5); gc[8]=255;
    if((m==0x13 && fault("PAL_BAD_LAYOUT")) ||
       (m==0x2e && fault("PAL_PACKBANK_BAD_LAYOUT"))) seq[4]=6;
    crtc[0x11]=0x8e; crtc[0x36]=fault("PAL_ET_LINEAR")?0x50:0x40; crtc[0x37]=0x0f; si=3; gi=4; ci=0; ai=0x20; phase=0;
    misc=(m==3?0x67:(reset_probe && m==0x12?0xe3:0x63)); mask=255; feature=0; di=0;
    crtc[0]=(unsigned char)(m==3?0x5f:m==0x13?0x4f:0x63);
    crtc[9]=(unsigned char)(m==3?0x4f:m==0x13?0x41:0x40);
    if(fault("PAL_SURVEY_DIFFERENT") && m==0x13) crtc[0x34]=8;
    for(i=0;i<768;++i) dac[i]=(unsigned char)(i&63u);
    if(m==3) memset(page_text,0,sizeof(page_text));
    shape=0x0607; pos=0;
}
static void check_end(void)
{
    unsigned i;
    if(!mode_sets || fault("PAL_TEXT_BAD")) return;
    assert(mode==3 && shape==0x0607 && pos==0x0a11);
    for(i=0;i<sizeof(page_text);++i) assert(page_text[i]==text_value(i));
}
static void initialize(void)
{
    unsigned i;
    if(initialized) return;
    initialized=1;
    reset_probe=(unsigned)fault("PAL_RESET_PROBE");
    pack_budget=(unsigned)fault("PAL_PACKBANK_BUDGET");
    if(getenv("PAL_ET_PAGES")) { board_et=1; pages=(unsigned)atoi(getenv("PAL_ET_PAGES")); }
    assert(pages==1 || pages==2 || pages==4);
    init_mode(3);
    for(i=0;i<sizeof(page_text);++i) page_text[i]=text_value(i);
    pos=0x0a11; if(fault("PAL_BAD_INITIAL")) rows=49;
    assert(atexit(check_end)==0);
}
int int86(int number,union REGS *in,union REGS *out)
{
    unsigned ah=in->h.ah,al=in->h.al;
    initialize();
    if(number==0x2f) {
        assert(!mode_sets);
        if(in->x.ax==0x160a && fault("PAL_WINDOWS")) out->x.ax=0;
        else if(in->x.ax==0x1600) out->h.al=fault("PAL_ENH")?3:0;
        return 0;
    }
    assert(number==0x10);
    switch(ah) {
    case 0: ++mode_sets;
        if(al==0x12 && fault("PAL_REFUSE")) break;
        init_mode(al); break;
    case 0x0f: out->h.al=(unsigned char)mode; out->h.ah=80; out->h.bh=0; break;
    case 1: assert(mode==3); shape=in->x.cx; break;
    case 2: assert(mode==3); pos=in->x.dx; break;
    case 3: out->x.cx=(unsigned short)shape;
        out->x.dx=(unsigned short)(pos+(mode_sets && fault("PAL_TEXT_BAD")?1:0)); break;
    default: assert(0);
    }
    return 0;
}
void *mock_dos_fp(unsigned seg,unsigned off)
{
    assert(initialized);
    if(seg==0x40 && off==0x84) return &rows;
    assert(seg==0xb800 && off==0 && mode==3); return page_text;
}
int inp(unsigned p)
{
    switch(p) {
    case 0x3c4: return si;
    case 0x3c5: assert(si<8); return seq[si];
    case 0x3ce: return gi;
    case 0x3cf: assert(gi<9); return gc[gi];
    case 0x3d4: return ci;
    case 0x3d5: assert(ci<64);
        if(ci==0x22u && !fault("PAL_LATCHREG_ABSENT")) {
            unsigned char b=latches[gc[4]&3u];
            if(fault("PAL_LATCHREG_CORRUPT")) latches[0]=0;
            return b;
        }
        return crtc[ci];
    case 0x3cc: return misc;
    case 0x3cd: assert(key || qual_key); return bank;
    case 0x3c2: return key?0x60:0;
    case 0x3d8: return mode_control;
    case 0x3ca: return feature;
    case 0x3da: {
        unsigned v;
        phase=0;
        v=(status_reads++%32u>=28u?9u:status_reads%4u==0?1u:0u);
        if(fault("PAL_QUAL_STATUS_STUCK")) v=0;
        if(board_et && !(v&8u)) v|=128u;
        return v;
    }
    case 0x3c0: return ai;
    case 0x3c1: assert((ai&31)<24); return attr[ai&31];
    case 0x3c6: return mask;
    case 0x3c7: return dac_read?3:0;
    case 0x3c8: return di/3u;
    case 0x3c9: {
        unsigned b;
        assert((seq[1]&32) && dac_read);
        b=dac[di]; di=(di+1u)%768u;
        if(replay_target && fault("PAL_ACCESS_DAC_BAD")) b^=1u;
        return b;
    }
    default: assert(0); return 0;
    }
}
int outp(unsigned p,int v)
{
    unsigned char b=(unsigned char)v;
    switch(p) {
    case 0x3bf: herc=b; break;
    case 0x3d8:
        mode_control=b;
        if(b==0x29) {
            qual_key=1;
            key=reset_probe && herc==1 && !fault("PAL_RESET_LOCK_EFFECTIVE") &&
                !fault("PAL_RESET_KEY_LOST");
            if(reset_probe && fault("PAL_RESET_LOCK_GC")) gc[6]^=1;
        }
        else if(b==0xa0 && herc==3) key=1;
        else assert(qual_key);
        break;
    case 0x3b8: assert(qual_key); break;
    case 0x3cd: assert(key || qual_key);
        if(!(reset_count && b && fault("PAL_ACCESS_DROP_BANK"))) {
            bank=b;
            if((seq[4]&8u) && fault("PAL_PACKBANK_STUCK")) bank&=15u;
        }
        break;
    case 0x3c4: si=b; break;
    case 0x3c5: assert(si<8);
        if(si==0 && (b&3u)==1u) {
            assert(!fault("PAL_SURVEY_DIFFERENT") && !fault("PAL_CROSS_PREFLIGHT_CHANGED"));
            ++reset_count;
            if(!reset_probe || fault("PAL_RESET_KEY_LOST")) key=0;
            if(reset_probe && fault("PAL_RESET_SCRATCH_LOST")) planes[0][0x1234u]^=1;
            if(reset_probe && fault("PAL_RESET_VRAM_LOST")) planes[3][4UL*65536UL-1]^=1;
            if(reset_probe && fault("PAL_RESET_AC_LOST")) phase=0;
            if(reset_probe && fault("PAL_RESET_DAC_LOST")) di=0;
            if(reset_probe && fault("PAL_RESET_LATCH_LOST")) latches[0]^=1;
            replay_armed=1; replay_target=0;
            if(fault("PAL_ACCESS_EXT_CHANGED")) crtc[0x36]^=1;
        }
        if(si==1 && !(b&32u) && replay_armed==0 && replay_target &&
           fault("PAL_CONTEXT_DROP_CLOCK")) break;
        seq[si]=b; break;
    case 0x3ce: gi=b; break;
    case 0x3cf: assert(gi<9); gc[gi]=b; break;
    case 0x3d4:
        /* Native v0260 ET4000AX qualification: CR22 cannot supply
         * latch values. RESET must use the mode-1 scratch transport. */
        assert(!reset_probe || b!=0x22u);
        if(b==0x32u && ++inventory_reads==5u && fault("PAL_CROSS_PREFLIGHT_CHANGED"))
            crtc[0x34]^=1;
        ci=b; break;
    case 0x3d5: assert(ci<64);
        if(ci==0 && reset_count && fault("PAL_CROSS_DROP_TIMING")) break;
        if(ci>=8 || !(crtc[0x11]&128)) crtc[ci]=b;
        break;
    case 0x3c2: assert((seq[0]&3)==1); misc=b; break;
    case 0x3da: feature=b; break;
    case 0x3c0:
        if(!phase) ai=b;
        else { assert((ai&31)<24); if((ai&31)!=22u || !qual_key || key || fault("PAL_QUAL_KEY_ALWAYS")) attr[ai&31]=b; }
        if(reset_probe && phase && ai==23u) {
            assert(!b && !fault("PAL_AC17_NONZERO"));
            if(fault("PAL_AC17_PALETTE")) dac[731]^=1;
            if(fault("PAL_AC17_DAMAGE")) planes[3][4UL*65536UL-1]^=1;
        }
        phase=!phase;
        if(replay_target && (b==0x13 || b==0x33) &&
           fault("PAL_ACCESS_AC_BAD")) phase=0;
        break;
    case 0x3c6:
        if(!(fault("PAL_REG_BAD") && mode==0x12 && mask==0 && b==255)) mask=b;
        break;
    case 0x3c7: case 0x3c8:
        dac_read=(p==0x3c7); di=(unsigned)b*3;
        replay_target=replay_armed && b==255u;
        if(replay_target) replay_armed=0;
        break;
    case 0x3c9:
        assert((seq[1]&32) && !dac_read && b<64);
        if(fault("PAL_ACCESS_BUFFERED")) {
            pending[di%3u]=b;
            if(di%3u==2u) memcpy(dac+di-2u,pending,3u);
        } else dac[di]=b;
        di=(di+1u)%768u;
        break;
    default: assert(0);
    }
    return b;
}
static unsigned plane(unsigned p)
{
    return fault("PAL_ALIAS") && p==3?1:p;
}
static void mapping(unsigned off)
{
    assert(off<65536UL && (seq[1]&32) && (seq[0]&3)==3);
    assert((seq[4]&14)==6 && (gc[6]&15)==5 && !(gc[5]&0x18));
    assert(!(gc[1]&15) && !(gc[3]&31) && gc[8]==255);
}
rg_u8 mock_vctx_ap_read(unsigned off)
{
    unsigned p;
    unsigned page=bank>>4;
    count_aperture();
    mapping(off);
    assert(page<pages);
    if(fault("PAL_ET_ALIAS") && page==pages-1) page=0;
    for(p=0;p<4;++p) latches[p]=planes[plane(p)][(rg_offset)page*65536UL+off];
    return latches[gc[4]&3];
}
void mock_vctx_ap_write(unsigned off,rg_u8 b)
{
    unsigned p, page=bank&15;
    count_aperture();
    mapping(off);
    assert(page<pages);
    if(fault("PAL_ET_ALIAS") && page==pages-1) page=0;
    assert((gc[5]&3)<=1);
    if(gc[5]&3) ++dumps;
    for(p=0;p<4;++p) if(seq[2]&(1u<<p)) {
        unsigned char value=(gc[5]&3)?latches[p]:b;
        if(reset_probe && (gc[5]&3u)==1u && !reset_count && p==2 &&
           fault("PAL_RESET_ENTRY_WITNESS_BAD")) value^=1u;
        if((gc[5]&3) && p==2 &&
           (fault("PAL_LATCH_BAD") ||
            (dumps==2 && fault("PAL_CAPTURE_ORACLE_BAD")) ||
            (dumps==3 && fault("PAL_RESTORE_ORACLE_BAD")))) value^=1;
        if(!(gc[5]&3) && dumps==2 && p==0 && off==111 && b==111 &&
           fault("PAL_RESTORE_BAD")) value^=1;
        planes[plane(p)][(rg_offset)page*65536UL+off]=value;
    }
}

/* Guest aperture model for MEMORY diagnostic. Deliberately independent
 * of vga_memory.c: scalar per-bit truth logic, explicit address
 * organization, selectable plausible address packing variants. */
static rg_offset guest_address(unsigned seg,unsigned off,int writing,
                               unsigned *read,unsigned *mask2)
{
    unsigned page=writing?(bank&15u):(bank>>4);
    int text_return=reset_probe && misc==0x67u && !bank && !seq[1] && reset_count &&
        ((seq[4]==2 && seq[2]==3 && gc[5]==0x10 && gc[6]==0x0e) ||
         (seq[4]==7 && seq[2]==4 && !gc[5] && gc[6]==4));
    assert(((seq[1]&32) || text_return) && (seq[0]&3)==3);
    *mask2=seq[2]&15u; *read=gc[4]&3u;
    if(seq[4]&8u) {
        assert(seg==0xa000u && (gc[6]&12u)==4u);
        *read=off&3u; *mask2&=1u<<*read;
        if(board_et && !fault("PAL_MEM_ALIGNED")) {
            /* Independent packed-byte model: the full 20-bit linear
             * byte address precedes the lane/row split. Faults are
             * explicit alternatives for the sparse diagnostic. */
            assert(page<pages*4u);
            if((writing && fault("PAL_PACKBANK_WRITE_SWAP")) ||
               (!writing && fault("PAL_PACKBANK_READ_SWAP")))
                page=writing?bank>>4:bank&15u;
            if(fault("PAL_PACKBANK_ALIAS")) page%=4u;
            if(fault("PAL_PACKBANK_WRONG_SCALE"))
                return (rg_offset)(page%pages)*65536UL+(off>>2);
            return ((rg_offset)page*65536UL+off)/4UL;
        }
        off=(fault("PAL_MEM_ALIGNED") || fault("PAL_ADDR_IBM"))?off&~3u:off>>2;
    } else if(!(seq[4]&4u)) {
        assert(seg==0xb800u && (gc[6]&12u)==12u && (gc[5]&16u));
        *read=(gc[4]&2u)|(off&1u);
        *mask2&=(off&1u)?10u:5u;
        off=(text_return || fault("PAL_MEM_ALIGNED") || fault("PAL_ADDR_IBM") || fault("PAL_ADDR_ET") || fault("PAL_ADDR_ALT_LATCH"))?off&~1u:off>>1;
    } else assert(seg==0xa000u && ((gc[6]&15u)==5u || text_return));
    assert(page<pages);
    return (rg_offset)page*65536UL+off;
}
rg_u8 mock_vctx_guest_read(unsigned seg,unsigned off)
{
    unsigned p,b,color,out=0,read,mask2;
    rg_offset addr=guest_address(seg,off,0,&read,&mask2);
    count_aperture();
    if((fault("PAL_ADDR_IBM") && ((seq[4]&8u) || !(seq[4]&4u))) ||
       (fault("PAL_ADDR_ET") && !(seq[4]&4u))) {
        /* Hypothesis: unchained address read bypasses latch update. */
        return planes[read][addr];
    }
    if(fault("PAL_ADDR_ALT_LATCH") && !(seq[4]&4u)) {
        for(p=0;p<4u;++p) latches[p]=planes[p][addr+1UL];
        return planes[read][addr];
    }
    for(p=0;p<4u;++p) latches[p]=planes[p][addr];
    if(!(gc[5]&8u)) return latches[read];
    for(b=0;b<8u;++b) {
        color=0;
        for(p=0;p<4u;++p) color|=((latches[p]>>b)&1u)<<p;
        if((color&gc[7]&15u)==(gc[2]&gc[7]&15u)) out|=1u<<b;
    }
    if(fault("PAL_MEM_BAD_READ")) out^=1u;
    return (rg_u8)out;
}
void mock_vctx_guest_write(unsigned seg,unsigned off,rg_u8 host)
{
    unsigned p,b,mode2=gc[5]&3u,read,mask2,old,d,value,op;
    rg_offset addr=guest_address(seg,off,1,&read,&mask2);
    count_aperture();
    if(reset_probe && seq[4]==7 && fault("PAL_RETURN_FONT_WRONG_PLANE")) mask2=2;
    for(p=0;p<4u;++p) if(mask2&(1u<<p)) {
        value=0;
        for(b=0;b<8u;++b) {
            old=(latches[p]>>b)&1u; d=old;
            if(mode2!=1u && (gc[8]&(1u<<b)) &&
               (mode2!=3u || (host&(1u<<((b+(gc[3]&7u))%8u))))) {
                if(mode2==3u) d=(gc[0]>>p)&1u;
                else {
                    if(mode2==2u) d=(host>>p)&1u;
                    else if(gc[1]&(1u<<p)) d=(gc[0]>>p)&1u;
                    else d=(host>>((b+(gc[3]&7u))%8u))&1u;
                }
                op=(gc[3]>>3)&3u;
                if(!(mode2==3u && fault("PAL_MEM_MODE3_NO_ALU"))) {
                    if(op==1u) d=d&&old;
                    else if(op==2u) d=d||old;
                    else if(op==3u) d=d!=old;
                }
            }
            value|=d<<b;
        }
        if(fault("PAL_MEM_BAD_WRITE") && mode2==2u && p==0u) value^=1u;
        planes[p][addr]=(rg_u8)value;
        if((seq[4]&8u) && fault("PAL_PACKBANK_GUARD")) {
            rg_offset guard=addr%1024UL==1023UL?addr-1UL:addr+1UL;
            assert(guard<(rg_offset)pages*65536UL);
            planes[p][guard]=(rg_u8)value;
        }
    }
    if(fault("PAL_MEM_BAD_LATCH")) latches[0]^=1u;
}
