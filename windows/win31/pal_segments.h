#ifndef PAL_SEGMENTS_H
#define PAL_SEGMENTS_H
/* Win16 adapter-only code placement. Never include in shared renderer or
 * hardware headers. Flat builds and host simulations use ordinary calls. */
#if defined(__WATCOMC__) && !defined(__386__)
#define PAL_SEGMENTED_CODE 1
#define PAL_DIAG_FAR __far
#else
#define PAL_SEGMENTED_CODE 0
#define PAL_DIAG_FAR
#endif
#endif
