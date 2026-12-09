/* SPDX-License-Identifier: Apache-2.0 */
/* Independent physical continuation oracle for the experimental access
 * shadow. Never use an observed hidden phase to calculate expectations. */
#include "vctx_access.h"
#include "et4k_state.h"
#include <string.h>

static PAL_VgaRegisterState baseline, saved, verify, observed;
static PAL_VgaAccessState shadow, retained;
static ET4K_ExtRegisters ext,current_ext;
static const rg_u8 initial255[3]={11,27,43}, initial0[3]={19,35,51};
static const rg_u8 guest255[3]={7,49,23}, guest0[3]={13,31,59};
static const rg_u8 clobber[3]={63,0,62};
static const char *stage,*mismatch_kind;
static unsigned mismatch_valid,mismatch_index,mismatch_want,mismatch_got;

static rg_u8 input(const PAL_VgaPaletteIo *io,unsigned p)
{
    return io->in_port(io->cookie,p);
}
static void output(const PAL_VgaPaletteIo *io,unsigned p,rg_u8 b)
{
    io->out_port(io->cookie,p,b);
}
static void guest_out(const PAL_VgaPaletteIo *io,unsigned p,rg_u8 b)
{
    output(io,p,b);
    pal_vga_access_observe(&shadow,p,1,b);
}
static rg_u8 guest_in(const PAL_VgaPaletteIo *io,unsigned p)
{
    rg_u8 b=input(io,p);
    pal_vga_access_observe(&shadow,p,0,b);
    return b;
}
static int equal(const char *kind,unsigned index,unsigned want,unsigned got)
{
    if(want==got) return 1;
    mismatch_valid=1; mismatch_kind=kind; mismatch_index=index;
    mismatch_want=want; mismatch_got=got;
    return 0;
}
static unsigned status_port(const PAL_VgaPaletteIo *io)
{
    return (input(io,0x3ccu)&1u)?0x3dau:0x3bau;
}
static void attr_write(const PAL_VgaPaletteIo *io,unsigned status,
                       rg_u8 index,rg_u8 value)
{
    (void)input(io,status);
    output(io,0x3c0u,index);
    output(io,0x3c0u,value);
}
static void rgb_write(const PAL_VgaPaletteIo *io,const rg_u8 *v)
{
    unsigned i;
    for(i=0;i<3u;++i) output(io,0x3c9u,v[i]);
}
static void enable_key(const PAL_VgaPaletteIo *io,unsigned status)
{
    /* Documented test-only KEY sequence. Never replay arbitrary config. */
    output(io,0x3bfu,3);
    output(io,status-2u,0xa0);
}
static int bank_set(const PAL_VgaPaletteIo *io,rg_u8 value)
{
    output(io,0x3cdu,value);
    return input(io,0x3cdu)==value;
}
static int shadow_unchanged(void)
{
    return shadow.known==retained.known && shadow.color_io==retained.color_io &&
           shadow.attr_index==retained.attr_index && shadow.attr_data==retained.attr_data &&
           shadow.dac_read==retained.dac_read && shadow.dac_index==retained.dac_index &&
           shadow.dac_component==retained.dac_component &&
           !memcmp(shadow.pending,retained.pending,2u);
}
static int run_case(const PAL_VgaPaletteIo *io,int et4k,rg_u8 target_bank,
                    unsigned reading,unsigned component,unsigned ac_data,unsigned pas)
{
    unsigned i,j,status=status_port(io);
    rg_u8 index=(rg_u8)(0x13u | (pas?0x20u:0u));
    mismatch_valid=0; ext.valid=0; current_ext.valid=0;
    stage="known baseline";
    /* Program predictable palette entries and AC indices, then normalise
     * via ordinary register capture. Independently verify actual values. */
    output(io,0x3c8u,255);
    rgb_write(io,initial255); rgb_write(io,initial0);
    attr_write(io,status,0x13u,2);
    attr_write(io,status,0x11u,4);
    if(!pal_vga_register_capture(io,&baseline) ||
       !equal("attribute",0x13u,2,baseline.attr[0x13]) ||
       !equal("attribute",0x11u,4,baseline.attr[0x11])) return 0;
    for(i=0;i<3u;++i) {
        if(!equal("palette",765u+i,initial255[i],baseline.dac[255][i]) ||
           !equal("palette",i,initial0[i],baseline.dac[0][i])) return 0;
    }
    if(et4k) {
        stage="extension inventory";
        enable_key(io,status);
        if(!bank_set(io,target_bank) ||
           !et4k_capture_extensions(io,&ext,1) ||
           (ext.crtc32_37[4]&0x30u)) return 0;
    }
    stage="guest prefix";
    if(!pal_vga_access_seed(&shadow,&baseline)) return 0;
    (void)guest_in(io,status);
    guest_out(io,0x3c0u,index);
    if(!ac_data) (void)guest_in(io,status);
    guest_out(io,reading?0x3c7u:0x3c8u,255);
    for(i=0;i<component;++i) {
        if(reading) {
            if(!equal("palette",765u+i,initial255[i],guest_in(io,0x3c9u)&63u)) return 0;
        } else guest_out(io,0x3c9u,guest255[i]);
    }
    if(!pal_vga_access_ready(&shadow) || shadow.attr_data!=ac_data ||
       shadow.attr_index!=index || shadow.dac_read!=reading ||
       shadow.dac_index!=255u || shadow.dac_component!=component) return 0;
    retained=shadow;

    stage="tracked capture";
    if(!pal_vga_access_capture(io,&shadow,&saved) || !shadow_unchanged()) return 0;

    /* Simulate another owner changing the physical state. This is
     * same-mode, screen-off; don't touch timings or aperture memory. */
    stage="clobber";
    attr_write(io,status,0x13u,1);
    attr_write(io,status,0x11u,6);
    output(io,0x3c8u,255); rgb_write(io,clobber); rgb_write(io,clobber);
    if(et4k && !bank_set(io,0)) return 0;
    stage="register replay";
    if(!pal_vga_register_restore(io,&saved,1,&verify)) return 0;
    if(et4k) {
        stage="extension bank replay";
        /* Base register replay includes synchronous reset. Reenable KEY
         * and independently check exact inventory before changing bank. */
        enable_key(io,status);
        if(!et4k_capture_extensions(io,&current_ext,1) ||
           !et4k_restore_extension_bank(io,&ext,1) ||
           input(io,0x3cdu)!=target_bank) return 0;
    }
    stage="hidden phase replay";
    if(!pal_vga_access_replay(io,&shadow,&saved) || !shadow_unchanged()) return 0;

    /* No status read, index reset or DOS call before continuing.
     * The oracle knows from the test case exactly what should be next. */
    stage="DAC continuation";
    for(i=component;i<3u;++i) {
        if(reading) {
            if(!equal("palette",765u+i,initial255[i],guest_in(io,0x3c9u)&63u)) return 0;
        } else guest_out(io,0x3c9u,guest255[i]);
    }
    for(i=0;i<3u;++i) {
        if(reading) {
            if(!equal("palette",i,initial0[i],guest_in(io,0x3c9u)&63u)) return 0;
        } else guest_out(io,0x3c9u,guest0[i]);
    }
    stage="AC continuation";
    if(ac_data) guest_out(io,0x3c0u,5);
    else {
        guest_out(io,0x3c0u,0x11u);
        guest_out(io,0x3c0u,9);
    }

    /* Compare the entire resulting palette and both relevant AC
     * registers against the pre-prefix baseline, not the saved image. */
    stage="continuation readback";
    if(!pal_vga_register_capture(io,&observed)) return 0;
    if(!reading) {
        memcpy(baseline.dac[255],guest255,3u);
        memcpy(baseline.dac[0],guest0,3u);
    }
    baseline.attr[ac_data?0x13u:0x11u]=(rg_u8)(ac_data?5:9);
    for(i=0;i<256u;++i)
        for(j=0;j<3u;++j)
            if(!equal("palette",3u*i+j,baseline.dac[i][j],observed.dac[i][j])) return 0;
    for(i=0;i<21u;++i)
        if(!equal("attribute",i,baseline.attr[i],observed.attr[i])) return 0;
    if(!equal("attribute selector",0,ac_data?index:0x11u,observed.attr_index)) return 0;
    stage="PASS";
    return 1;
}

static void dump_extension(FILE *report,const char *label,const ET4K_ExtRegisters *s)
{
    unsigned i;
    if(!s->valid) return;
    fprintf(report,"%s CR32-37=",label);
    for(i=0;i<6u;++i) fprintf(report,"%s%02X",i?",":"",(unsigned)s->crtc32_37[i]);
    fprintf(report," SR06-07=%02X,%02X AC16=%02X 3CD=%02X\n",
            (unsigned)s->seq6_7[0],(unsigned)s->seq6_7[1],
            (unsigned)s->attr16,(unsigned)s->bank);
}

int pal_vctx_access_test(const PAL_VgaPaletteIo *io,int et4k,
                          rg_offset capacity,FILE *report)
{
    unsigned read,component,ac,pas,passed=0;
    rg_u8 bank=et4k?(capacity==1048576UL?0x32u:capacity==524288UL?0x10u:0):0;
    if(!report || !io || !io->in_port || !io->out_port ||
       (et4k && capacity!=262144UL && capacity!=524288UL && capacity!=1048576UL))
        return 0;
    fprintf(report,"Access suite: mode 12, target bank=%02X, 24 cases\n",(unsigned)bank);
    for(read=0;read<2u;++read)
        for(component=0;component<3u;++component)
            for(ac=0;ac<2u;++ac)
                for(pas=0;pas<2u;++pas) {
                    int ok;
                    fprintf(report,"Starting access %s component=%u AC=%s PAS=%u\n",
                            read?"read":"write",component,ac?"data":"address",pas);
                    if(fflush(report)!=0) return 0;
                    ok=run_case(io,et4k,bank,read,component,ac,pas);
                    if(mismatch_valid)
                        fprintf(report,"Mismatch %s index=%u expected=%02X actual=%02X\n",
                                mismatch_kind,mismatch_index,mismatch_want,mismatch_got);
                    fprintf(report,"%s: access %s component=%u AC=%s PAS=%u phase=%s\n",
                            ok?"PASS":"FAIL",read?"read":"write",component,
                            ac?"data":"address",pas,stage);
                    if(et4k && (!passed || !ok)) {
                        dump_extension(report,"ET4K saved", &ext);
                        dump_extension(report,"ET4K pre-bank replay", &current_ext);
                    }
                    if(!ok) return 0;
                    ++passed;
                }
    fprintf(report,"Access cases passed=%u/24\n",passed);
    return passed==24u;
}
