/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_access.h"
#include <string.h>

void pal_vga_access_invalidate(PAL_VgaAccessState *s)
{
    if (s) memset(s, 0, sizeof(*s));
}

int pal_vga_access_seed(PAL_VgaAccessState *s, const PAL_VgaRegisterState *r)
{
    if (!s) return 0;
    pal_vga_access_invalidate(s);
    if (!r || !r->valid || r->attr_index > 63u) return 0;
    s->known = PAL_VGA_KNOWN_ALL;
    s->color_io = (rg_u8)(r->misc & 1u);
    s->attr_index = r->attr_index;
    return 1;
}

static void dac_start(PAL_VgaAccessState *s, int reading, rg_u8 index)
{
    s->known |= PAL_VGA_KNOWN_DAC;
    s->dac_read = (rg_u8)(reading != 0);
    s->dac_index = index;
    s->dac_component = 0;
    s->pending[0] = s->pending[1] = 0;
}

void pal_vga_access_observe(PAL_VgaAccessState *s, unsigned p,
                            int write, rg_u8 value)
{
    if (!s) return;
    if ((p == 0x3c2u && write) || (p == 0x3ccu && !write)) {
        s->color_io = (rg_u8)(value & 1u);
        s->known |= PAL_VGA_KNOWN_MISC;
    } else if (!write && (p == 0x3dau || p == 0x3bau)) {
        if (!(s->known & PAL_VGA_KNOWN_MISC)) s->known &= ~PAL_VGA_KNOWN_AC;
        else if (p == (s->color_io ? 0x3dau : 0x3bau)) {
            s->attr_data = 0;
            s->known |= PAL_VGA_KNOWN_AC;
        }
    } else if (p == 0x3c0u) {
        if (!write) {
            s->attr_index = (rg_u8)(value & 63u);
            s->known |= PAL_VGA_KNOWN_INDEX;
        } else if (!(s->known & PAL_VGA_KNOWN_AC)) {
            s->known &= ~PAL_VGA_KNOWN_INDEX;
        } else {
            if (!s->attr_data) {
                s->attr_index = (rg_u8)(value & 63u);
                s->known |= PAL_VGA_KNOWN_INDEX;
            }
            s->attr_data = (rg_u8)!s->attr_data;
        }
    } else if (write && (p == 0x3c7u || p == 0x3c8u)) {
        dac_start(s, p == 0x3c7u, value);
    } else if (!write && p == 0x3c7u) {
        if ((s->known & PAL_VGA_KNOWN_DAC) &&
            (value & 3u) != (s->dac_read ? 3u : 0u))
            s->known &= ~PAL_VGA_KNOWN_DAC;
    } else if (!write && p == 0x3c8u) {
        /* Write-address readback at a complete RGB boundary only.
         * Do not infer an in-progress read address or subcomponent. */
        if ((s->known & PAL_VGA_KNOWN_DAC) && !s->dac_read &&
            !s->dac_component && value != s->dac_index)
            s->known &= ~PAL_VGA_KNOWN_DAC;
    } else if (p == 0x3c9u && (s->known & PAL_VGA_KNOWN_DAC)) {
        if (!!write == !!s->dac_read || s->dac_component > 2u) {
            s->known &= ~PAL_VGA_KNOWN_DAC;
            return;
        }
        if (write && s->dac_component < 2u)
            s->pending[s->dac_component] = (rg_u8)(value & 63u);
        if (++s->dac_component == 3u) {
            s->dac_component = 0;
            s->dac_index = (rg_u8)(s->dac_index + 1u);
            s->pending[0] = s->pending[1] = 0;
        }
    }
}

int pal_vga_access_ready(const PAL_VgaAccessState *s)
{
    return s && s->known == PAL_VGA_KNOWN_ALL && s->color_io <= 1u &&
           s->attr_index <= 63u && s->attr_data <= 1u && s->dac_read <= 1u &&
           s->dac_component <= 2u && s->pending[0] <= 63u && s->pending[1] <= 63u;
}

static int compatible(const PAL_VgaAccessState *s, const PAL_VgaRegisterState *r)
{
    return pal_vga_access_ready(s) && r && r->valid &&
           (r->misc & 1u) == s->color_io && r->attr_index == s->attr_index;
}

static int io_valid(const PAL_VgaPaletteIo *io)
{
    return io && io->in_port && io->out_port;
}

static int visible_match(const PAL_VgaPaletteIo *io, const PAL_VgaAccessState *s)
{
    return (io->in_port(io->cookie, 0x3ccu) & 1u) == s->color_io &&
           (io->in_port(io->cookie, 0x3c0u) & 63u) == s->attr_index &&
           (io->in_port(io->cookie, 0x3c7u) & 3u) == (s->dac_read ? 3u : 0u) &&
           (s->dac_read || s->dac_component ||
            io->in_port(io->cookie, 0x3c8u) == s->dac_index);
}

int pal_vga_access_capture(const PAL_VgaPaletteIo *io, const PAL_VgaAccessState *s,
                           PAL_VgaRegisterState *r)
{
    if (!r) return 0;
    r->valid = 0;
    if (!io_valid(io) || !pal_vga_access_ready(s) || !visible_match(io,s))
        return 0;
    if (!pal_vga_register_capture(io,r)) return 0;
    if (!compatible(s,r)) {
        r->valid = 0;
        return 0;
    }
    return 1;
}

/* Check actual SR1 without altering its selector on success. */
static int blank_running(const PAL_VgaPaletteIo *io)
{
    rg_u8 index = io->in_port(io->cookie, 0x3c4u);
    int ok;
    io->out_port(io->cookie, 0x3c4u, 0);
    ok = io->in_port(io->cookie, 0x3c4u) == 0 &&
         (io->in_port(io->cookie, 0x3c5u) & 3u) == 3u;
    if (ok) {
        io->out_port(io->cookie, 0x3c4u, 1);
        ok = io->in_port(io->cookie, 0x3c4u) == 1 &&
             (io->in_port(io->cookie, 0x3c5u) & 0x20u);
    }
    io->out_port(io->cookie, 0x3c4u, index);
    return ok && io->in_port(io->cookie, 0x3c4u) == index;
}

int pal_vga_access_replay(const PAL_VgaPaletteIo *io, const PAL_VgaAccessState *s,
                          const PAL_VgaRegisterState *r)
{
    unsigned i,status;
    if (!io_valid(io) || !compatible(s,r) ||
        io->in_port(io->cookie,0x3ccu) != r->misc ||
        (io->in_port(io->cookie,0x3c0u) & 63u) != s->attr_index ||
        !blank_running(io)) return 0;

    /* Restore DAC cursor by starting a fresh cycle. Never read data
     * in write mode or write data in read mode. */
    io->out_port(io->cookie, s->dac_read ? 0x3c7u : 0x3c8u, s->dac_index);
    if ((io->in_port(io->cookie,0x3c7u) & 3u) != (s->dac_read ? 3u : 0u) ||
        (!s->dac_read && io->in_port(io->cookie,0x3c8u) != s->dac_index))
        return 0;
    for (i=0;i<s->dac_component;++i) {
        if (s->dac_read) {
            if ((io->in_port(io->cookie,0x3c9u) & 63u) != r->dac[s->dac_index][i])
                return 0;
        } else io->out_port(io->cookie,0x3c9u,s->pending[i]);
    }
    /* Set AC phase LAST. A later retrace/status polling read would
     * reset the flip-flop, so no such access after this operation. */
    status = s->color_io ? 0x3dau : 0x3bau;
    (void)io->in_port(io->cookie,status);
    io->out_port(io->cookie,0x3c0u,s->attr_index);
    if ((io->in_port(io->cookie,0x3c0u) & 63u) != s->attr_index) return 0;
    if (!s->attr_data) (void)io->in_port(io->cookie,status);
    return 1;
}
