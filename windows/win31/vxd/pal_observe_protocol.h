#ifndef PAL_OBSERVE_PROTOCOL_H
#define PAL_OBSERVE_PROTOCOL_H
/* SPDX-License-Identifier: Apache-2.0 */
/* Private experiment, DOS-visible low words only. No client addresses.
 * Exact five-word signature plus a bank selector; old PALVMM untouched.
 * Reply AX=magic BX=version CX=epoch DX/SI/DI=bank values.
 * The epoch is nonzero, monotonic, and saturates at 0xffff; at saturation
 * the report is explicitly invalid rather than claiming consistency. */
#define PAL_O_AX 0xe7aau
#define PAL_O_BX 0x5041u
#define PAL_O_CX 0x4c56u
#define PAL_O_DX 0x4f42u
#define PAL_O_VERSION 0x0235u
#define PAL_O_BANK 0xa500u
#define PAL_O_REPLY 0x504fu
#define PAL_O_NOTE_SLOTS 8u
#define PAL_O_NOTE_FIRST 8u
#define PAL_O_BANKS (PAL_O_NOTE_FIRST+2u*PAL_O_NOTE_SLOTS)
#define PAL_O_NOTE_SCHEDULE 1u
#define PAL_O_NOTE_REFUSED 2u
#define PAL_O_NOTE_MISSED 3u
#define PAL_O_NOTE_STAGE_SHIFT 8
#define PAL_O_NOTE_SUSPENDED 0x0800u
#define PAL_O_NOTE_REASON_SHIFT 12
#define PAL_O_NOTE_SYSTEM 0x4000u
#define PAL_O_SYSTEM 1u
#define PAL_O_GUEST 2u
#define PAL_O_NO_GRANTS 4u
#define PAL_O_CLOSING 8u
#define PAL_O_OVERFLOW 16u
#define PAL_O_FLAGS 31u
/* Bank 0: flags, seen low, seen high
 * Bank 1: created, initialized, stopped
 * Bank 2: destroyed, terminating, registered guests (includes stopped)
 * Bank 3: current generation low/high, native stage
 * Bank 4: missed, refused, unexpected hardware
 * Bank 5: current handle low/high, suspends
 * Bank 6: last generation low/high, resumes
 * Bank 7: unusual scheduling notices, all diagnostic notes, stored notes
 * Each note: tag (message low byte, previous stage bits 8..10,
 * previous suspended bit 11, reason bits 12..13, system bit 14),
 * generation low/high; then handle low/high, observation epoch.
 * Last eight notes in chronological order; unused banks all zero.
 * Epoch and count overflow refuse evidence; no handle or generation
 * is ever supplied by the client. All information is observational. */
#endif
