#ifndef PAL_WIN31_PM_SELECTOR_H
#define PAL_WIN31_PM_SELECTOR_H
/* SPDX-License-Identifier: Apache-2.0 */
/* CPU observations only; no selector loads, memory access, or authority. */
#define PAL_PM_SEL_LAR  1u
#define PAL_PM_SEL_LSL  2u
#define PAL_PM_SEL_VERR 4u
#define PAL_PM_SEL_VERW 8u
#define PAL_PM_SEL_ALL 15u
typedef struct PAL_PmSelectorObservation {
    unsigned short flags, cpl;
    unsigned long rights, limit;
} PAL_PmSelectorObservation;

/* The candidate private data descriptor must be present, writable,
 * expand-up, USE16, byte-granular, at actual application privilege,
 * with inclusive limit FFFFh. Does NOT observe base or paging. */
int pal_pm_selector_is_window(unsigned short,const PAL_PmSelectorObservation *);

#ifdef __WATCOMC__
void __far __cdecl pal_pm_observe16(unsigned short,
                                   PAL_PmSelectorObservation __far *);
#endif
#endif
