/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_state.h"
#include <string.h>

static rg_u8 in(const PAL_VgaPaletteIo *io, unsigned port)
{
    return io->in_port(io->cookie, port);
}

static void out(const PAL_VgaPaletteIo *io, unsigned port, rg_u8 val)
{
    io->out_port(io->cookie, port, val);
}

static int io_valid(const PAL_VgaPaletteIo *io)
{
    return io && io->in_port && io->out_port;
}

static unsigned crtc_port(rg_u8 misc)
{
    return (misc & 1u) ? 0x3d4u : 0x3b4u;
}

static void indexed_write(const PAL_VgaPaletteIo *io, unsigned port,
                          unsigned index, rg_u8 val)
{
    out(io, port, (rg_u8)index);
    out(io, port + 1u, val);
}

rg_u8 pal_vga_index_read(const PAL_VgaPaletteIo *io, unsigned port, unsigned index)
{
    rg_u8 old = in(io, port), value;
    out(io, port, (rg_u8)index);
    value = in(io, port + 1u);
    out(io, port, old);
    return value;
}

static void attr_select(const PAL_VgaPaletteIo *io, unsigned status, rg_u8 index)
{
    (void)in(io, status);
    out(io, 0x3c0u, index);
}

static void attr_finish(const PAL_VgaPaletteIo *io, unsigned status, rg_u8 index)
{
    attr_select(io, status, (rg_u8)(index & 0x3fu));
    (void)in(io, status); /* known address phase */
}

rg_u8 pal_vga_attr_read(const PAL_VgaPaletteIo *io, unsigned status, unsigned index)
{
    rg_u8 old = in(io, 0x3c0u), value;
    /* Palette indices < 16 require PAS clear during palette access. */
    attr_select(io, status, (rg_u8)index);
    value = in(io, 0x3c1u);
    attr_finish(io, status, old);
    return value;
}

static int palette_valid(const PAL_VgaRegisterState *s)
{
    unsigned i, j;
    for (i = 0; i < 256u; ++i)
        for (j = 0; j < 3u; ++j)
            if (s->dac[i][j] > 63u) return 0;
    return 1;
}

int pal_vga_register_capture(const PAL_VgaPaletteIo *io, PAL_VgaRegisterState *s)
{
    unsigned crtc, status, i, j;
    rg_u8 clock;
    int ok;
    if (!s) return 0;
    s->valid = 0;
    if (!io_valid(io)) return 0;
    s->misc = in(io, 0x3ccu);
    crtc = crtc_port(s->misc);
    status = crtc + 6u;
    s->feature = in(io, 0x3cau);
    s->seq_index = in(io, 0x3c4u);
    s->crtc_index = in(io, crtc);
    s->gc_index = in(io, 0x3ceu);
    s->attr_index = (rg_u8)(in(io, 0x3c0u) & 0x3fu);
    for (i = 0; i < 5u; ++i)
        s->seq[i] = pal_vga_index_read(io, 0x3c4u, i);
    if ((s->seq[0] & 3u) != 3u) return 0;
    clock = s->seq[1];
    indexed_write(io, 0x3c4u, 1u, (rg_u8)(clock | 0x20u));
    ok = pal_vga_index_read(io, 0x3c4u, 1u) == (rg_u8)(clock | 0x20u);
    if (ok) {
        for (i = 0; i < 25u; ++i)
            s->crtc[i] = pal_vga_index_read(io, crtc, i);
        for (i = 0; i < 9u; ++i)
            s->gc[i] = pal_vga_index_read(io, 0x3ceu, i);
        for (i = 0; i < 21u; ++i) {
            attr_select(io, status, (rg_u8)i);
            s->attr[i] = in(io, 0x3c1u);
        }
        attr_finish(io, status, s->attr_index);
        /* Index write normalizes baseline DAC access before mask read;
         * never use repeated 3C6 reads or hidden command protocols. */
        out(io, 0x3c8u, 0);
        s->pel_mask = in(io, 0x3c6u);
        out(io, 0x3c7u, 0);
        for (i = 0; i < 256u; ++i)
            for (j = 0; j < 3u; ++j)
                s->dac[i][j] = in(io, 0x3c9u);
        out(io, 0x3c8u, 0);
        ok = palette_valid(s);
    }
    indexed_write(io, 0x3c4u, 1u, clock);
    if (pal_vga_index_read(io, 0x3c4u, 1u) != clock) ok = 0;
    out(io, 0x3c4u, s->seq_index);
    s->valid = ok != 0;
    return ok;
}

/* Exact same-board readback, apart from deliberate screen blanking.
 * Avoid comparing struct padding or volatile status registers. */
static int same_blank(const PAL_VgaRegisterState *a,
                      const PAL_VgaRegisterState *b)
{
    return a->misc == b->misc && a->feature == b->feature &&
           a->seq_index == b->seq_index && a->gc_index == b->gc_index &&
           a->crtc_index == b->crtc_index && a->attr_index == b->attr_index &&
           a->seq[0] == b->seq[0] &&
           (rg_u8)(a->seq[1] | 0x20u) == b->seq[1] &&
           !memcmp(a->seq + 2, b->seq + 2, 3) &&
           !memcmp(a->crtc, b->crtc, sizeof(a->crtc)) &&
           !memcmp(a->gc, b->gc, sizeof(a->gc)) &&
           !memcmp(a->attr, b->attr, sizeof(a->attr)) &&
           a->pel_mask == b->pel_mask &&
           !memcmp(a->dac, b->dac, sizeof(a->dac));
}

int pal_vga_register_restore(const PAL_VgaPaletteIo *io,
                             const PAL_VgaRegisterState *s, int hold_blank,
                             PAL_VgaRegisterState *scratch)
{
    rg_u8 old_clock, clock, protect, reset;
    unsigned crtc, status, i, j;
    if (!io_valid(io) || !s || !scratch || scratch == s || !s->valid ||
        (s->seq[0] & 3u) != 3u ||
        s->attr_index > 0x3fu || !palette_valid(s)) return 0;
    /* No attempt on an already stopped sequencer. For fault recovery
     * the platform must first establish a verified quiet baseline. */
    reset = pal_vga_index_read(io, 0x3c4u, 0);
    if ((reset & 3u) != 3u) return 0;
    old_clock = pal_vga_index_read(io, 0x3c4u, 1u);
    indexed_write(io, 0x3c4u, 1u, (rg_u8)(old_clock | 0x20u));
    if (!(pal_vga_index_read(io, 0x3c4u, 1u) & 0x20u)) return 0;

    /* Hold synchronous reset across clock change; keep display blank
     * while replaying timing, mapping, attribute and DAC registers. */
    indexed_write(io, 0x3c4u, 0, (rg_u8)(reset & ~2u));
    if ((pal_vga_index_read(io, 0x3c4u, 0) & 3u) != 1u)
        goto early_failure;
    out(io, 0x3c2u, s->misc);
    if (in(io, 0x3ccu) != s->misc) goto early_failure;
    clock = (rg_u8)(s->seq[1] | 0x20u);
    indexed_write(io, 0x3c4u, 1u, clock);
    if (pal_vga_index_read(io, 0x3c4u, 1u) != clock) goto early_failure;
    for (i = 2; i < 5u; ++i)
        indexed_write(io, 0x3c4u, i, s->seq[i]);
    indexed_write(io, 0x3c4u, 0, s->seq[0]);
    if (pal_vga_index_read(io, 0x3c4u, 0) != s->seq[0]) goto early_failure;

    crtc = crtc_port(s->misc);
    status = crtc + 6u;
    /* CRTC 00-07 writes protected by CR11 bit 7. Unlock using current
     * value, then restore target CR11 last. */
    protect = pal_vga_index_read(io, crtc, 0x11u);
    indexed_write(io, crtc, 0x11u, (rg_u8)(protect & 0x7fu));
    if (pal_vga_index_read(io, crtc, 0x11u) & 0x80u) goto early_failure;
    for (i = 0; i < 25u; ++i)
        if (i != 0x11u) indexed_write(io, crtc, i, s->crtc[i]);
    indexed_write(io, crtc, 0x11u, s->crtc[0x11u]);
    for (i = 0; i < 9u; ++i)
        indexed_write(io, 0x3ceu, i, s->gc[i]);
    out(io, status, s->feature);
    for (i = 0; i < 21u; ++i) {
        attr_select(io, status, (rg_u8)i);
        out(io, 0x3c0u, s->attr[i]);
    }
    out(io, 0x3c8u, 0);
    out(io, 0x3c6u, s->pel_mask);
    out(io, 0x3c8u, 0);
    for (i = 0; i < 256u; ++i)
        for (j = 0; j < 3u; ++j)
            out(io, 0x3c9u, s->dac[i][j]);
    out(io, 0x3c8u, 0);
    out(io, crtc, s->crtc_index);
    out(io, 0x3ceu, s->gc_index);
    attr_finish(io, status, s->attr_index);
    out(io, 0x3c4u, s->seq_index);

    if (!pal_vga_register_capture(io, scratch) || !same_blank(s, scratch)) {
        /* No automatic rollback: a partially replayed image is unsafe. */
        old_clock = pal_vga_index_read(io, 0x3c4u, 1u);
        indexed_write(io, 0x3c4u, 1u, (rg_u8)(old_clock | 0x20u));
        out(io, 0x3c4u, s->seq_index);
        return 0;
    }
    if (!hold_blank) clock = s->seq[1];
    indexed_write(io, 0x3c4u, 1u, clock);
    if (pal_vga_index_read(io, 0x3c4u, 1u) != clock) {
        old_clock = pal_vga_index_read(io, 0x3c4u, 1u);
        indexed_write(io, 0x3c4u, 1u, (rg_u8)(old_clock | 0x20u));
        out(io, 0x3c4u, s->seq_index);
        return 0;
    }
    out(io, 0x3c4u, s->seq_index);
    return 1;

early_failure:
    /* Do not address the target CRTC if the port selection did not
     * verify. Best effort release reset and retain blanking. */
    old_clock = pal_vga_index_read(io, 0x3c4u, 1u);
    indexed_write(io, 0x3c4u, 1u, (rg_u8)(old_clock | 0x20u));
    indexed_write(io, 0x3c4u, 0, reset);
    return 0;
}
