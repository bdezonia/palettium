#ifndef PAL_WIN31_VDD_LAB_TRACE_H
#define PAL_WIN31_VDD_LAB_TRACE_H
/* SPDX-License-Identifier: Apache-2.0 */
/* Explicit emulator lab only; no I/O or argument evaluation in ordinary
 * builds. First terminal refusal freezes the displays through teardown. */
/* Red upper nibble. Preserve the first terminal failure. */
#define PAL_EXIT_INGRESS   0x10u
#define PAL_EXIT_LEAVE     0x30u
#define PAL_EXIT_TERM_RC   0x50u
#define PAL_EXIT_SYSTEM_RC 0x60u
#define PAL_EXIT_CRIT_RC   0x70u
#define PAL_EXIT_FAILED    0x80u
#define PAL_EXIT_TERMINATE 0x90u
#define PAL_EXIT_ROSTER    0xa0u
#define PAL_EXIT_ENTRY     0xb0u
#define PAL_EXIT_FENCE     0xc0u
#define PAL_EXIT_RESTORE   0xd0u
#define PAL_EXIT_CLOSE     0xe0u
#define PAL_EXIT_RELEASE   0xf0u
#ifdef PAL_VDD_LAB_COM2
#ifndef PAL_VDD_LAB_TRACE
#error COM2 capture requires explicit lab trace
#endif
void pal_vdd_lab_page_registers(unsigned misc,const unsigned char *seq,const unsigned char *gc,
                                unsigned long exposed);
void pal_vdd_lab_page_failure(unsigned page,unsigned code,unsigned long layout);
void pal_vdd_lab_first_loss(unsigned port,unsigned index,unsigned value,unsigned prior,unsigned reason);
void pal_vdd_lab_first_block(unsigned port,unsigned index,unsigned value,unsigned prior);
void pal_vdd_lab_reset_entry(unsigned misc,unsigned clock,unsigned phases,unsigned attr);
void pal_vdd_lab_reset_state(unsigned config,unsigned step,int pending);
void pal_vdd_lab_event(unsigned kind,unsigned port,unsigned value,unsigned state);
void pal_vdd_lab_terminal(unsigned message,unsigned rc,unsigned flags,unsigned phase);
#define PAL_TRACE_EVENT(k,p,v,s) pal_vdd_lab_event((k),(p),(v),(s))
#define PAL_TRACE_TERMINAL(m,r,f,p) pal_vdd_lab_terminal((unsigned)(m),(r),(f),(p))
#else
#define PAL_TRACE_EVENT(k,p,v,s) ((void)0)
#define PAL_TRACE_TERMINAL(m,r,f,p) ((void)0)
#endif
#ifdef PAL_VDD_LAB_TRACE
void pal_vdd_lab_mark(unsigned stage,unsigned detail);
void pal_vdd_lab_layout(unsigned stage,unsigned detail,unsigned flags);
void pal_vdd_lab_control(unsigned message);
void pal_vdd_lab_freeze(unsigned reason);
void pal_vdd_lab_exit(unsigned outcome);
#define PAL_TRACE(stage,detail) pal_vdd_lab_mark((stage),(unsigned)(detail))
#define PAL_TRACE_CONTROL(message) pal_vdd_lab_control((unsigned)(message))
#define PAL_TRACE_FREEZE(reason) pal_vdd_lab_freeze((reason))
#define PAL_TRACE_EXIT(outcome) pal_vdd_lab_exit((unsigned)(outcome))
#else
#define PAL_TRACE(stage,detail) ((void)0)
#define PAL_TRACE_CONTROL(message) ((void)0)
#define PAL_TRACE_FREEZE(reason) ((void)0)
#define PAL_TRACE_EXIT(outcome) ((void)0)
#endif
#endif
