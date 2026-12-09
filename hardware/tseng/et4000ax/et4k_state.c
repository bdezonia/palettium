/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k_state.h"
#include <string.h>
#include <limits.h>

#define BANK_PORT 0x3cdu

/* Inventory used as a restore guard must establish which register
 * actually responded, not merely read plausible values. */
static int indexed_read_checked(const PAL_VgaPaletteIo *io, unsigned port,
                                rg_u8 index, rg_u8 *value)
{
    rg_u8 old=io->in_port(io->cookie,port);
    int ok;
    io->out_port(io->cookie,port,index);
    ok=io->in_port(io->cookie,port)==index;
    if(ok) *value=io->in_port(io->cookie,port+1u);
    io->out_port(io->cookie,port,old);
    return ok && io->in_port(io->cookie,port)==old;
}
static int attr_read_checked(const PAL_VgaPaletteIo *io, unsigned status,
                             rg_u8 index, rg_u8 *value)
{
    rg_u8 old=(rg_u8)(io->in_port(io->cookie,0x3c0u)&63u);
    int ok;
    (void)io->in_port(io->cookie,status);
    io->out_port(io->cookie,0x3c0u,index);
    ok=(io->in_port(io->cookie,0x3c0u)&63u)==index;
    if(ok) *value=io->in_port(io->cookie,0x3c1u);
    (void)io->in_port(io->cookie,status);
    io->out_port(io->cookie,0x3c0u,old);
    (void)io->in_port(io->cookie,status);
    return ok && (io->in_port(io->cookie,0x3c0u)&63u)==old;
}

int et4k_capture_extensions(const PAL_VgaPaletteIo *io, ET4K_ExtRegisters *s,
                            int key_confirmed)
{
    unsigned i, crtc;
    rg_u8 reset,clock;
    if (!s) return 0;
    s->valid = 0;
    if (!key_confirmed || !io || !io->in_port || !io->out_port) return 0;
    if (!indexed_read_checked(io,0x3c4u,0,&reset) || (reset&3u)!=3u ||
        !indexed_read_checked(io,0x3c4u,1,&clock) || !(clock&0x20u)) return 0;
    crtc = (io->in_port(io->cookie, 0x3ccu) & 1u) ? 0x3d4u : 0x3b4u;
    for (i = 0; i < 6u; ++i)
        if(!indexed_read_checked(io,crtc,(rg_u8)(0x32u+i),&s->crtc32_37[i]))
            return 0;
    for (i = 0; i < 2u; ++i)
        if(!indexed_read_checked(io,0x3c4u,(rg_u8)(6u+i),&s->seq6_7[i]))
            return 0;
    if(!attr_read_checked(io,crtc+6u,0x16u,&s->attr16)) return 0;
    s->bank = io->in_port(io->cookie, BANK_PORT);
    s->valid = 1;
    return 1;
}

int et4k_restore_extension_bank(const PAL_VgaPaletteIo *io,
                                 const ET4K_ExtRegisters *saved,
                                 int key_confirmed)
{
    ET4K_ExtRegisters current;
    if (!saved || !saved->valid || !key_confirmed ||
        (saved->crtc32_37[4] & 0x30u)) return 0;
    if (!et4k_capture_extensions(io, &current, key_confirmed) ||
        memcmp(current.crtc32_37, saved->crtc32_37, 6u) ||
        memcmp(current.seq6_7, saved->seq6_7, 2u) ||
        current.attr16 != saved->attr16) return 0;

    io->out_port(io->cookie, BANK_PORT, saved->bank);
    if (io->in_port(io->cookie, BANK_PORT) == saved->bank) return 1;
    /* No success if target selection is not established. Best effort
     * return to entry selectors; caller retains exclusive fault state. */
    io->out_port(io->cookie, BANK_PORT, current.bank);
    (void)io->in_port(io->cookie, BANK_PORT);
    return 0;
}

/* Satisfy only the simple packed memory path. More modes require a
 * separate verified setup (e.g. raw planes, text, latches), not weaker
 * checks on an arbitrary current adapter configuration. */
static int packed_mapping(const ET4K_State *s)
{
    PAL_VgaPaletteIo io;
    io.cookie = s->io.cookie;
    io.in_port = s->io.in_port;
    io.out_port = s->io.out_port;
    return (io.in_port(io.cookie, 0x3ccu) & 2u) &&
           (pal_vga_index_read(&io, 0x3c4u, 0u) & 3u) == 3u &&
           (pal_vga_index_read(&io, 0x3c4u, 1u) & 0x20u) &&
           (pal_vga_index_read(&io, 0x3c4u, 2u) & 15u) == 15u &&
           (pal_vga_index_read(&io, 0x3c4u, 4u) & 0x0eu) == 0x0eu &&
           !(pal_vga_index_read(&io, 0x3ceu, 1u) & 15u) &&
           !(pal_vga_index_read(&io, 0x3ceu, 3u) & 0x1fu) &&
           (pal_vga_index_read(&io, 0x3ceu, 5u) & 0x7bu) == 0x40u &&
           (pal_vga_index_read(&io, 0x3ceu, 6u) & 15u) == 5u &&
           pal_vga_index_read(&io, 0x3ceu, 8u) == 255u;
}

static int select_bank(ET4K_State *s, rg_u8 value)
{
    s->io.out_port(s->io.cookie, BANK_PORT, value);
    return s->io.in_port(s->io.cookie, BANK_PORT) == value;
}

static int transfer(ET4K_State *s, const RG_VideoStore *backing,
                    rg_u8 *buf, unsigned bytes, int restoring)
{
    rg_offset off = 0, room, remain;
    unsigned bank, pos, count, i;
    rg_u8 original, requested;
    int ok = 1, verify = 0;
    /* Native 16-bit unsigned already guarantees the upper bound.
     * Retain the explicit check on wider host builds. */
#if UINT_MAX > 65535UL
    if (bytes > 65535UL) return 0;
#endif
    if (!s || !backing || !buf || !bytes ||
        (s->capacity != 262144UL && s->capacity != 524288UL &&
         s->capacity != 1048576UL) || backing->capacity != s->capacity ||
        !s->io.in_port || !s->io.out_port || !s->io.mem_read ||
        (restoring ? (!backing->read || !s->io.mem_write) : !backing->write))
        return 0;
    if (!packed_mapping(s)) return 0;

    original = s->io.in_port(s->io.cookie, BANK_PORT);
    s->bank_valid = 0;
    for (;;) {
        while (off < s->capacity) {
            bank = (unsigned)(off >> 16);
            pos = (unsigned)(off & 65535UL);
            room = 65536UL - (rg_offset)pos;
            remain = s->capacity - off;
            if (room > remain) room = remain;
            count = room < (rg_offset)bytes ? (unsigned)room : bytes;
            /* Read and write selectors both select the same bank for
             * verification. Do not depend on stale rendering cache. */
            requested = (rg_u8)((bank << 4) | bank);
            if (!pos && !select_bank(s, requested)) {
                ok = 0;
                break;
            }
            if (restoring) {
                if (!backing->read(backing->cookie, off, buf, count)) {
                    ok = 0;
                    break;
                }
                if (!verify) {
                    if (s->io.mem_write_block)
                        s->io.mem_write_block(s->io.cookie, pos, buf, count);
                    else
                        for (i = 0; i < count; ++i)
                            s->io.mem_write(s->io.cookie, pos + i, buf[i]);
                } else {
                    for (i = 0; i < count; ++i)
                        if (s->io.mem_read(s->io.cookie, pos + i) != buf[i]) {
                            ok = 0;
                            break;
                        }
                    if (!ok) break;
                }
            } else {
                if (s->io.mem_read_block)
                    s->io.mem_read_block(s->io.cookie, pos, buf, count);
                else
                    for (i = 0; i < count; ++i)
                        buf[i] = s->io.mem_read(s->io.cookie, pos + i);
                if (!backing->write(backing->cookie, off, buf, count)) {
                    ok = 0;
                    break;
                }
            }
            off += count;
        }
        /* Verify the entire image AFTER all writes: immediate per-bank
         * readback alone misses aliasing that overwrites earlier banks. */
        if (!ok || !restoring || verify) break;
        verify = 1;
        off = 0;
    }
    if (!select_bank(s, original)) ok = 0;
    else {
        /* Synchronize both cached nibbles even though validity is clear;
         * next renderer transaction must still explicitly select a bank. */
        s->read_bank = (unsigned)(original >> 4);
        s->write_bank = (unsigned)(original & 15u);
    }
    return ok;
}

int et4k_capture_vram(ET4K_State *s, const RG_VideoStore *store,
                      rg_u8 *scratch, unsigned bytes)
{
    return transfer(s, store, scratch, bytes, 0);
}

int et4k_restore_vram(ET4K_State *s, const RG_VideoStore *store,
                      rg_u8 *scratch, unsigned bytes)
{
    return transfer(s, store, scratch, bytes, 1);
}
