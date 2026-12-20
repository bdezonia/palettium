#ifndef PAL_WIN31_VDD_LAB_TRACE_H
#define PAL_WIN31_VDD_LAB_TRACE_H
/* SPDX-License-Identifier: Apache-2.0 */
/* Explicit emulator lab only; no I/O or argument evaluation in ordinary
 * builds. First terminal refusal freezes the displays through teardown. */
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
