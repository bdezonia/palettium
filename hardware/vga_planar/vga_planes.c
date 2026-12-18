/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_planes.h"
#include <string.h>

#define SEQ 0x3c4u
#define GC  0x3ceu

/* Only memory-address/pipeline fields. Do not touch clock/reset, font
 * selectors, display timing or extensions; keep reserved bits. */
typedef struct MapReg {
    unsigned port, index;
    rg_u8 mask, value;
} MapReg;

enum {
    MAP_MASK, MEM_MODE, ENABLE_SR, ROTATE, READ_MAP, GFX_MODE,
    GFX_MISC, BIT_MASK, MAP_COUNT
};

static const MapReg map_regs[MAP_COUNT] = {
    { SEQ, 2, 0x0f, 0x00 },   /* no plane writes until explicitly selected */
    { SEQ, 4, 0x0e, 0x06 },   /* extended memory, sequential, no chain-4 */
    { GC,  1, 0x0f, 0x00 },   /* disable set/reset */
    { GC,  3, 0x1f, 0x00 },   /* no rotate, logical replace */
    { GC,  4, 0x03, 0x00 },   /* initial read plane */
    { GC,  5, 0x1b, 0x00 },   /* read/write mode 0, no odd/even */
    { GC,  6, 0x0f, 0x05 },   /* graphics, no chain odd/even, A000 64K */
    { GC,  8, 0xff, 0xff }    /* all bits supplied by CPU in write mode 0 */
};

typedef struct Mapping {
    rg_u8 seq_index, gc_index;
    rg_u8 original[MAP_COUNT], flat[MAP_COUNT];
} Mapping;

static rg_u8 input(const PAL_VgaPlaneIo *io, unsigned p)
{
    return io->ports.in_port(io->ports.cookie, p);
}

static void output(const PAL_VgaPlaneIo *io, unsigned p, rg_u8 v)
{
    io->ports.out_port(io->ports.cookie, p, v);
}

static int select_index(const PAL_VgaPlaneIo *io, unsigned p, unsigned index)
{
    output(io, p, (rg_u8)index);
    return input(io, p) == (rg_u8)index;
}

static int get_reg(const PAL_VgaPlaneIo *io, unsigned p, unsigned index, rg_u8 *v)
{
    if (!select_index(io, p, index)) return 0;
    *v = input(io, p + 1u);
    return 1;
}

/* Check selected index before DATA write, then check readback. */
static int set_reg(const PAL_VgaPlaneIo *io, unsigned which, rg_u8 v)
{
    const MapReg *r = &map_regs[which];
    if (!select_index(io, r->port, r->index)) return 0;
    output(io, r->port + 1u, v);
    return input(io, r->port + 1u) == v;
}

static int choose(const PAL_VgaPlaneIo *io, const Mapping *m,
                  unsigned which, unsigned v)
{
    const MapReg *r = &map_regs[which];
    return set_reg(io, which, (rg_u8)((m->flat[which] & ~r->mask) | v));
}

static int restore_indices(const PAL_VgaPlaneIo *io, const Mapping *m)
{
    int ok = select_index(io, SEQ, m->seq_index);
    if (!select_index(io, GC, m->gc_index)) ok = 0;
    return ok;
}

/* Read a complete original mapping before any data writes. */
static int save_mapping(const PAL_VgaPlaneIo *io, Mapping *m)
{
    rg_u8 reset, clock;
    unsigned i;
    int ok;
    m->seq_index = input(io, SEQ);
    m->gc_index = input(io, GC);
    ok = (input(io, 0x3ccu) & 2u) &&
         get_reg(io, SEQ, 0, &reset) && (reset & 3u) == 3u &&
         get_reg(io, SEQ, 1, &clock) && (clock & 0x20u);
    if (ok) {
        for (i = 0; i < MAP_COUNT; ++i) {
            const MapReg *r = &map_regs[i];
            if (!get_reg(io, r->port, r->index, &m->original[i])) {
                ok = 0;
                break;
            }
            m->flat[i] = (rg_u8)((m->original[i] & ~r->mask) | r->value);
        }
    }
    if (!restore_indices(io, m)) ok = 0;
    return ok;
}

static int enter_mapping(const PAL_VgaPlaneIo *io, const Mapping *m)
{
    unsigned i;
    for (i = 0; i < MAP_COUNT; ++i)
        if (!set_reg(io, i, m->flat[i])) return 0;
    return 1;
}

/* Always try ALL original registers and selectors, including after
 * partial setup. Mask writes during mapping changes, restore mask last. */
static int exit_mapping(const PAL_VgaPlaneIo *io, const Mapping *m)
{
    unsigned i;
    int ok = set_reg(io, MAP_MASK, m->flat[MAP_MASK]);
    for (i = 1; i < MAP_COUNT; ++i)
        if (!set_reg(io, i, m->original[i])) ok = 0;
    if (!set_reg(io, MAP_MASK, m->original[MAP_MASK])) ok = 0;
    if (!restore_indices(io, m)) ok = 0;
    return ok;
}

static rg_offset plane_bytes(const PAL_VgaPlaneBanks *banks)
{
    return PAL_VGA_PLANE_BYTES * (banks ? banks->pages : 1u);
}

static int select_page(const PAL_VgaPlaneBanks *banks, rg_offset pos)
{
    return !banks || banks->select(banks->cookie, (unsigned)(pos >> 16));
}

static int common_valid(const PAL_VgaPlaneIo *io, const PAL_VgaPlaneBanks *banks,
                        const RG_VideoStore *s, rg_u8 *buf, unsigned n)
{
    return io && io->ports.in_port && io->ports.out_port && io->read &&
           (!banks || (banks->pages && banks->pages <= 16u &&
                       banks->select && banks->finish)) &&
           s && s->capacity == 4UL * plane_bytes(banks) && buf && n &&
           (rg_offset)n <= 65535UL;
}

/* Plane-major image with explicit window selections. Never cross a
 * 64KiB aperture boundary; each plane may span multiple windows. */
static int copy_planes(const PAL_VgaPlaneIo *io, const Mapping *m,
                       const PAL_VgaPlaneBanks *banks,
                       const RG_VideoStore *s, rg_u8 *buf, unsigned n,
                       int restoring, int verify)
{
    unsigned p, count, window_off;
    rg_offset pos, off, remain, size = plane_bytes(banks);
    for (p = 0; p < 4u; ++p) {
        if (restoring && !verify) {
            if (!choose(io, m, MAP_MASK, 1u << p)) return 0;
        } else if (!choose(io, m, READ_MAP, p)) return 0;
        for (pos = 0; pos < size; pos += count) {
            window_off = (unsigned)(pos & 65535UL);
            if (!window_off && !select_page(banks, pos)) return 0;
            remain = PAL_VGA_PLANE_BYTES - (rg_offset)window_off;
            count = remain < (rg_offset)n ? (unsigned)remain : n;
            off = p * size + pos;
            if (!restoring) {
                if (!io->read(io->ports.cookie, window_off, buf, count) ||
                    !s->write(s->cookie, off, buf, count)) return 0;
            } else {
                if (!s->read(s->cookie, off, buf, count)) return 0;
                if (!verify) {
                    if (!io->write(io->ports.cookie, window_off, buf, count))
                        return 0;
                } else {
                    if (!io->read(io->ports.cookie, window_off, buf+n, count) ||
                        memcmp(buf, buf+n, count)) return 0;
                }
            }
        }
    }
    return 1;
}

/* In direct mode 0, write all eight bits independently of old latches.
 * Attempt all scratch repairs even if one plane callback fails. */
static int write_scratch(const PAL_VgaPlaneIo *io, const Mapping *m,
                          unsigned address, const rg_u8 *bytes)
{
    unsigned p;
    int ok;
    if (!set_reg(io, GFX_MODE, m->flat[GFX_MODE])) return 0;
    ok = 1;
    for (p = 0; p < 4u; ++p) {
        if (!choose(io, m, MAP_MASK, 1u << p)) {
            ok = 0;
            continue;
        }
        if (!io->write(io->ports.cookie, address, bytes+p, 1u)) ok = 0;
    }
    return ok;
}

static int read_scratch(const PAL_VgaPlaneIo *io, const Mapping *m,
                         unsigned address, rg_u8 *bytes)
{
    unsigned p;
    for (p = 0; p < 4u; ++p)
        if (!choose(io, m, READ_MAP, p) ||
            !io->read(io->ports.cookie, address, bytes+p, 1u)) return 0;
    return 1;
}

/* NO aperture reads before this call: mode 1 writes existing latches
 * to known scratch. Mode 0 repair keeps memory intact on success.
 * Even a failed dump write may have altered some scratch bytes. */
static int dump_latches(const PAL_VgaPlaneIo *io, const Mapping *m,
                         const PAL_VgaLatchScratch *scratch, rg_u8 *latches)
{
    unsigned address = (unsigned)(scratch->address & 65535UL);
    rg_u8 ignored = 0, observed[4];
    int ok, repaired;
    if (!choose(io, m, MAP_MASK, 15u) ||
        !choose(io, m, GFX_MODE, 1u)) return 0;
    ok = io->write(io->ports.cookie, address, &ignored, 1u);
    if (ok) ok = read_scratch(io, m, address, latches);
    repaired = write_scratch(io, m, address, scratch->original);
    if (repaired)
        repaired = read_scratch(io, m, address, observed) &&
                   !memcmp(observed, scratch->original, 4u);
    if (!repaired) {
        /* Unlike the final latch repair, this early repair can be read
         * back: original latches are already saved. Any mismatch means
         * no complete image, even if best-effort repair now succeeds. */
        (void)write_scratch(io, m, address, scratch->original);
        ok = 0;
    }
    return ok;
}

/* Reconstruct latches LAST: write saved bytes, read them back (each
 * read loads ALL four latches), then restore scratch using CPU writes
 * only. The final repair cannot be verified via another aperture read. */
static int load_latches(const PAL_VgaPlaneIo *io, const Mapping *m,
                         unsigned address, const rg_u8 *latches,
                         const rg_u8 *original)
{
    rg_u8 observed[4];
    int ok = write_scratch(io, m, address, latches);
    if (ok) ok = read_scratch(io, m, address, observed) &&
                 !memcmp(observed, latches, 4u);
    if (!write_scratch(io, m, address, original)) ok = 0;
    return ok;
}

int pal_vga_capture_banked_planes(const PAL_VgaPlaneIo *io,
                           const PAL_VgaPlaneBanks *banks, const RG_VideoStore *s,
                           rg_u8 *buf, unsigned n,
                           const PAL_VgaLatchScratch *scratch,
                           PAL_VgaLatchImage *latches)
{
    Mapping m;
    int ok, dumped = 0;
    if (latches) latches->valid = 0;
    if (!common_valid(io, banks, s, buf, n) || !s->write ||
        (!!scratch != !!latches) ||
        (scratch && (!io->write || scratch->address >= plane_bytes(banks))))
        return 0;
    if (!save_mapping(io, &m)) return 0;
    ok = enter_mapping(io, &m);
    if (ok && scratch) {
        dumped = select_page(banks, scratch->address) &&
                 dump_latches(io, &m, scratch, latches->bytes);
        ok = dumped;
    }
    if (ok) ok = copy_planes(io, &m, banks, s, buf, n, 0, 0);
    /* Even on backing failure, try to preserve the outgoing latches. */
    if (dumped && !(select_page(banks, scratch->address) &&
                    load_latches(io, &m, (unsigned)(scratch->address & 65535UL),
                                 latches->bytes, scratch->original))) ok = 0;
    if (banks && !banks->finish(banks->cookie)) ok = 0;
    if (!exit_mapping(io, &m)) ok = 0;
    if (latches) latches->valid = ok != 0;
    return ok;
}

int pal_vga_restore_banked_planes(const PAL_VgaPlaneIo *io,
                           const PAL_VgaPlaneBanks *banks, const RG_VideoStore *s,
                           rg_u8 *buf, unsigned n, rg_offset latch_address,
                           const PAL_VgaLatchImage *latches)
{
    Mapping m;
    rg_u8 original[4];
    unsigned p;
    int ok;
    if (!common_valid(io, banks, s, buf, n) || n < 2u || !s->read || !io->write ||
        (latches && (!latches->valid || latch_address >= plane_bytes(banks))))
        return 0;
    if (latches) {
        /* Read target scratch bytes from stable private backing before
         * touching any hardware. Neither latch nor memory image mutates. */
        for (p = 0; p < 4u; ++p)
            if (!s->read(s->cookie, p * plane_bytes(banks) + latch_address,
                         original+p, 1u)) return 0;
    }
    if (!save_mapping(io, &m)) return 0;
    ok = enter_mapping(io, &m);
    if (ok) ok = copy_planes(io, &m, banks, s, buf, n/2u, 1, 0);
    /* Post-all-writes verification, including plane aliasing. */
    if (ok) ok = copy_planes(io, &m, banks, s, buf, n/2u, 1, 1);
    if (ok && latches) ok = select_page(banks, latch_address) &&
                            load_latches(io, &m, (unsigned)(latch_address & 65535UL),
                                         latches->bytes, original);
    if (banks && !banks->finish(banks->cookie)) ok = 0;
    if (!exit_mapping(io, &m)) ok = 0;
    return ok;
}

/* Preserve the native-qualified base-VGA public interface. */
int pal_vga_capture_planes(const PAL_VgaPlaneIo *io, const RG_VideoStore *s,
                           rg_u8 *buf, unsigned n,
                           const PAL_VgaLatchScratch *scratch, PAL_VgaLatchImage *latches)
{
    return pal_vga_capture_banked_planes(io, NULL, s, buf, n, scratch, latches);
}

int pal_vga_restore_planes(const PAL_VgaPlaneIo *io, const RG_VideoStore *s,
                           rg_u8 *buf, unsigned n,
                           rg_offset address, const PAL_VgaLatchImage *latches)
{
    return pal_vga_restore_banked_planes(io, NULL, s, buf, n, address, latches);
}

/* Do not call capture/restore of the register image: AC and DAC
 * phases belong to the live guest. Only the blank bit is borrowed. */
int pal_vga_snapshot_banked_latches(const PAL_VgaPlaneIo *io,
                  const PAL_VgaPlaneBanks *banks,const PAL_VgaLatchScratch *scratch,
                  PAL_VgaLatchImage *latches)
{
    Mapping m;
    rg_u8 index,clock=0,reset;
    int ok,have_clock=0,have_mapping=0;
    if(latches) latches->valid=0;
    if(!io || !io->ports.in_port || !io->ports.out_port || !io->read ||
       !io->write || !scratch || !latches ||
       (banks && (!banks->pages || banks->pages>16u || !banks->select || !banks->finish)) ||
       scratch->address>=plane_bytes(banks)) return 0;
    index=input(io,SEQ);
    ok=(input(io,0x3ccu)&2u) && get_reg(io,SEQ,0,&reset) &&
       (reset&3u)==3u && get_reg(io,SEQ,1,&clock);
    if(ok) {
        have_clock=1;
        output(io,SEQ+1u,(rg_u8)(clock|0x20u));
        ok=input(io,SEQ+1u)==(rg_u8)(clock|0x20u);
    }
    if(!select_index(io,SEQ,index)) ok=0;
    if(ok) {
        have_mapping=save_mapping(io,&m);
        ok=have_mapping && enter_mapping(io,&m) &&
           select_page(banks,scratch->address) &&
           dump_latches(io,&m,scratch,latches->bytes);
        if(ok) ok=load_latches(io,&m,(unsigned)(scratch->address&65535UL),
                             latches->bytes,scratch->original);
        if(banks && have_mapping && !banks->finish(banks->cookie)) ok=0;
        if(have_mapping && !exit_mapping(io,&m)) ok=0;
    }
    if(have_clock) {
        if(!select_index(io,SEQ,1u)) ok=0;
        else {
            output(io,SEQ+1u,clock);
            if(input(io,SEQ+1u)!=clock) ok=0;
        }
        if(!select_index(io,SEQ,index)) ok=0;
    }
    latches->valid=ok!=0;
    return ok;
}
