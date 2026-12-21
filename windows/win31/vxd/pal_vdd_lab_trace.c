/* SPDX-License-Identifier: Apache-2.0 */
#include "pal_vdd_lab_trace.h"
#include "pal_vdd_bus.h"

/* This is a separate debug card, not a video backend operation; only
 * the explicit lab compiler define may enable these fixed byte writes.
 * No detection by arbitrary I/O, no ISR, no allocation or VMM calls. */
#ifdef PAL_VDD_LAB_TRACE
static unsigned started,frozen,red;
/* Opt-in disposable emulator with a dedicated COM2. Record original
 * callbacks in resident memory. Transmit only at terminal boundaries.
 * No guest files, VMM service, CRT data, allocation or IRQ is needed. */
#ifdef PAL_VDD_LAB_COM2
#define UART 0x2f8u
#define BEFORE 256u
#define AFTER 256u
typedef struct TraceEvent {
    unsigned short port,value,repeat;
    unsigned char kind,state;
} TraceEvent;
static TraceEvent events[BEFORE+AFTER];
static unsigned next,count,after,loss,dumped,uart_dead,emitting;
static unsigned long older,later;
static unsigned lcr,ier,dll,dlm,green,stage_byte,detail_byte;
static unsigned last_page,last_code;
static unsigned blocked_port,blocked_index,blocked_value,blocked_prior,loss_value;
static unsigned long last_layout,reg_exposed;
static unsigned reg_valid,reg_misc;
static unsigned char reg_seq[5],reg_gc[9];
void pal_vdd_lab_page_registers(unsigned misc,const unsigned char *seq,const unsigned char *gc,
                                unsigned long exposed)
{
    unsigned i;
    if(dumped || reg_valid) return;
    reg_valid=1; reg_misc=misc; reg_exposed=exposed;
    for(i=0;i<5u;++i) reg_seq[i]=seq[i];
    for(i=0;i<9u;++i) reg_gc[i]=gc[i];
}
/* The startup reset may finish long before another reset starts on
 * exit. Keep the most recent assertion and its own completion state. */
static unsigned reset_seen,reset_done,reset_misc,reset_clock,reset_phases,reset_attr,reset_config,reset_step;
void pal_vdd_lab_reset_entry(unsigned misc,unsigned clock,unsigned phases,unsigned attr)
{
    if(dumped) return;
    reset_seen=1; reset_done=0; reset_step=0;
    reset_misc=misc; reset_clock=clock; reset_phases=phases; reset_attr=attr;
}
void pal_vdd_lab_reset_state(unsigned config,unsigned step,int pending)
{
    if(dumped || !reset_seen || reset_done) return;
    /* A refused assertion can still carry the previous map step count. */
    reset_config=config;
    if(pending || reset_step) reset_step=step;
    reset_done=!pending;
}
void pal_vdd_lab_page_failure(unsigned page,unsigned code,unsigned long layout)
{
    if(!dumped) { last_page=page; last_code=code; last_layout=layout; }
}

void pal_vdd_lab_event(unsigned kind,unsigned port,unsigned value,unsigned state)
{
    TraceEvent *e;
    unsigned slot;
    if(dumped) return;
    if(loss && after==AFTER) { ++later; return; }
    if((loss && after) || (!loss && count)) {
        slot=loss?BEFORE+after-1u:(next+BEFORE-1u)%BEFORE;
        e=&events[slot];
        if(e->kind==kind && e->port==port && e->value==value &&
           e->state==state && e->repeat<65535u) { ++e->repeat; return; }
    }
    if(loss) slot=BEFORE+after++;
    else {
        slot=next;
        next=(next+1u)%BEFORE;
        if(count<BEFORE) ++count; else older+=events[slot].repeat;
    }
    e=&events[slot];
    e->kind=(unsigned char)kind; e->state=(unsigned char)state;
    e->port=(unsigned short)port; e->value=(unsigned short)value; e->repeat=1;
    if(kind=='L') loss=1;
}
void pal_vdd_lab_first_block(unsigned port,unsigned index,unsigned value,unsigned prior)
{
    if(!dumped && !blocked_port) {
        blocked_port=port; blocked_index=index; blocked_value=value; blocked_prior=prior;
    }
}
void pal_vdd_lab_first_loss(unsigned port,unsigned index,unsigned value,unsigned prior,unsigned reason)
{
    if(!loss && !dumped) {
        loss_value=value;
        pal_vdd_lab_event('L',port,(index<<8)|prior,reason);
    }
}
static int wait_uart(unsigned mask)
{
    unsigned n,status;
    for(n=0;n<8192u;++n) {
        status=pal_vdd_os_in8(UART+5u);
        if(status==255u) break;
        if((status&mask)==mask) return 1;
    }
    uart_dead=1;
    return 0;
}
static int uart_begin(void)
{
    if(emitting || uart_dead || !wait_uart(0x60u)) return 0;
    emitting=1;
    lcr=pal_vdd_os_in8(UART+3u);
    pal_vdd_os_out8(UART+3u,3);
    ier=pal_vdd_os_in8(UART+1u);
    pal_vdd_os_out8(UART+1u,0);
    pal_vdd_os_out8(UART+3u,0x83u);
    dll=pal_vdd_os_in8(UART); dlm=pal_vdd_os_in8(UART+1u);
    pal_vdd_os_out8(UART,1); pal_vdd_os_out8(UART+1u,0);
    pal_vdd_os_out8(UART+3u,3);
    return 1;
}
static void uart_end(void)
{
    if(!uart_dead) (void)wait_uart(0x60u);
    pal_vdd_os_out8(UART+3u,0x83u);
    pal_vdd_os_out8(UART,dll); pal_vdd_os_out8(UART+1u,dlm);
    pal_vdd_os_out8(UART+3u,3); pal_vdd_os_out8(UART+1u,ier);
    pal_vdd_os_out8(UART+3u,lcr);
    emitting=0;
}
static void character(unsigned c)
{
    if(!uart_dead && wait_uart(0x20u)) pal_vdd_os_out8(UART,c);
}
static void field(unsigned long value,unsigned digits)
{
    unsigned n;
    character(' ');
    while(digits) {
        --digits;
        n=(unsigned)((value>>(4u*digits))&15u);
        character(n<10u?'0'+n:'A'+n-10u);
    }
}
static void line_end(void) { character(13); character(10); }
static void event_line(const TraceEvent *e)
{
    character(e->kind); field(e->port,4); field(e->value,4);
    field(e->state,2); field(e->repeat,4); line_end();
}
static void dump_events(unsigned reason)
{
    unsigned i,slot;
    dumped=1;
    if(!uart_begin()) return;
    character('V'); field(0x0308u,4); field(reason,2);
    field(older,8); field(later,8); line_end();
    character('K'); field(stage_byte,2); field(detail_byte,2); field(green,2);
    field(red,2); line_end();
    if(last_code) {
        character('D'); field(last_page,4); field(last_code,4);
        field(last_layout,6); line_end();
    }
    if(reg_valid) {
        character('H'); field(reg_misc,2);
        for(i=0;i<5u;++i) field(reg_seq[i],2);
        for(i=0;i<9u;++i) field(reg_gc[i],2);
        field(reg_exposed,8); line_end();
    }
    if(blocked_port) {
        character('G'); field(blocked_port,4); field(blocked_index,2);
        field(blocked_value,2); field(blocked_prior,2); line_end();
    }
    if(loss) {
        /* First loss is the final entry in the frozen pre-loss ring. */
        const TraceEvent *first=&events[(next+BEFORE-1u)%BEFORE];
        character('X'); field(first->port,4); field(first->value>>8,2);
        field(loss_value,2); field(first->state,2); line_end();
    }
    if(reset_seen) {
        character('Q'); field(reset_misc,2); field(reset_clock,2); field(reset_phases,2);
        field(reset_attr,2); field(reset_config,2); field(reset_step,2); line_end();
    }
    /* Put the nearest original owner I/O before the long listing.
     * A host capture can end in its first 4 KiB. Keep the complete
     * chronological ring below for captures that reach the trailer. */
    if(loss) {
        unsigned n=0;
        slot=next;
        for(i=0;i<count && n<16u;++i) {
            const TraceEvent *e;
            slot=(slot+BEFORE-1u)%BEFORE;
            e=&events[slot];
            if(e->kind=='W' || e->kind=='R' || e->kind=='I') {
                character('N'); character(' '); event_line(e); ++n;
            }
        }
    }
    slot=(next+BEFORE-count)%BEFORE;
    for(i=0;i<count && !uart_dead;++i) {
        event_line(&events[slot]); slot=(slot+1u)%BEFORE;
    }
    for(i=0;i<after && !uart_dead;++i) event_line(&events[BEFORE+i]);
    character('Z'); line_end();
    uart_end();
}
void pal_vdd_lab_terminal(unsigned message,unsigned rc,unsigned flags,unsigned phase)
{
    if(!dumped || !uart_begin()) return;
    character('T'); field(message,4); field(rc,2); field(flags,2);
    field(phase,2); field(red,2); line_end();
    uart_end();
}
#endif

static void reg(unsigned index,unsigned value)
{
#ifdef PAL_VDD_LAB_COM2
    if(index==1u) green=value&255u;
    if(index==4u) stage_byte=value&255u;
    if(index==2u) detail_byte=value&255u;
#endif
    pal_vdd_os_out8(0x7au,index);
    pal_vdd_os_out8(0x7bu,value&255u);
}
static void start(void)
{
    if(!started) {
        /* Only the known ISABugger registers, no destructive reset. */
        started=1;
        reg(0,0); reg(1,0);
    }
}
void pal_vdd_lab_mark(unsigned stage,unsigned detail)
{
    if(frozen) return;
    start();
    reg(4,stage); reg(2,detail);
}
void pal_vdd_lab_layout(unsigned stage,unsigned detail,unsigned flags)
{
    if(frozen) return;
    start();
    reg(1,flags);
    pal_vdd_lab_mark(stage,detail);
}
void pal_vdd_lab_control(unsigned message)
{
    if(frozen) return;
    start();
    reg(1,message);
    pal_vdd_lab_mark(0x10u,message);
}
void pal_vdd_lab_freeze(unsigned reason)
{
    if(frozen) return;
    start();
    frozen=1;
    red=reason&15u;
    reg(0,red);
#ifdef PAL_VDD_LAB_COM2
    dump_events(reason);
#endif
}
void pal_vdd_lab_exit(unsigned outcome)
{
    unsigned prior=red&0xf0u;
    if(!frozen || !outcome || outcome>0xf0u || (outcome&15u)) return;
    /* Only the red bank changes. Keep the terminal cause, and make
     * exit failure sticky if a repeated terminal message arrives. */
    if(prior && prior!=0x20u && prior!=0x40u) return;
    red=(red&15u)|outcome;
    reg(0,red);
}
#endif

/* Real lab ordinal 0Dh remains terminal. This entry never claims that
 * service succeeded. Ordinary untraced builds make no diagnostic I/O. */
void PAL_LIFE_CALL pal_vdd_lab_update_stop(void)
{
    PAL_TRACE(0x64u,0x0du);
    PAL_TRACE_FREEZE(2u);
}
