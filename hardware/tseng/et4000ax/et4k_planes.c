/* SPDX-License-Identifier: Apache-2.0 */
#include "et4k_planes.h"

#define BANK_PORT 0x3cdu

typedef struct Banks {
    const PAL_VgaPaletteIo *io;
    rg_u8 original;
} Banks;

static int bank_write(Banks *b, rg_u8 value)
{
    b->io->out_port(b->io->cookie, BANK_PORT, value);
    return b->io->in_port(b->io->cookie, BANK_PORT) == value;
}
static int select_bank(void *cookie, unsigned page)
{
    Banks *b = cookie;
    return bank_write(b, (rg_u8)((page << 4) | page));
}
static int finish_bank(void *cookie)
{
    Banks *b = cookie;
    return bank_write(b, b->original);
}

/* CR36[5:4]=00: segmented VGA-compatible address interpretation.
 * KEY is a caller-established precondition, not proven by plausible
 * readback. Do not attempt to enable or change CR36 in this adapter. */
static int setup(const PAL_VgaPlaneIo *io, rg_offset capacity, int key,
                 Banks *b, PAL_VgaPlaneBanks *banks)
{
    const PAL_VgaPaletteIo *p;
    unsigned port;
    rg_u8 old, raw;
    int ok;
    if (!io || !key || !io->ports.in_port || !io->ports.out_port ||
        (capacity != 262144UL && capacity != 524288UL && capacity != 1048576UL))
        return 0;
    p = &io->ports;
    port = (p->in_port(p->cookie, 0x3ccu) & 1u) ? 0x3d4u : 0x3b4u;
    old = p->in_port(p->cookie, port);
    p->out_port(p->cookie, port, 0x36u);
    ok = p->in_port(p->cookie, port) == 0x36u;
    raw = p->in_port(p->cookie, port+1u);
    p->out_port(p->cookie, port, old);
    if (!ok || p->in_port(p->cookie, port) != old || (raw & 0x30u))
        return 0;
    b->io = p;
    b->original = p->in_port(p->cookie, BANK_PORT);
    banks->cookie = b;
    banks->pages = (unsigned)(capacity / PAL_VGA_MEMORY_BYTES);
    banks->select = select_bank;
    banks->finish = finish_bank;
    return 1;
}

int et4k_capture_planes(const PAL_VgaPlaneIo *io, rg_offset capacity,
                        int key, const RG_VideoStore *store,
                        rg_u8 *buf, unsigned n, const PAL_VgaLatchScratch *scratch,
                        PAL_VgaLatchImage *latches)
{
    Banks b;
    PAL_VgaPlaneBanks banks;
    int ok;
    if (latches) latches->valid = 0;
    if (!setup(io, capacity, key, &b, &banks)) return 0;
    ok = pal_vga_capture_banked_planes(io, &banks, store, buf, n, scratch, latches);
    if (b.io->in_port(b.io->cookie, BANK_PORT) != b.original) {
        ok = 0;
        if (latches) latches->valid = 0;
    }
    return ok;
}

int et4k_restore_planes(const PAL_VgaPlaneIo *io, rg_offset capacity,
                        int key, const RG_VideoStore *store,
                        rg_u8 *buf, unsigned n, rg_offset address,
                        const PAL_VgaLatchImage *latches)
{
    Banks b;
    PAL_VgaPlaneBanks banks;
    int ok;
    if (!setup(io, capacity, key, &b, &banks)) return 0;
    ok = pal_vga_restore_banked_planes(io, &banks, store, buf, n, address, latches);
    return ok && b.io->in_port(b.io->cookie, BANK_PORT) == b.original;
}

int et4k_snapshot_latches(const PAL_VgaPlaneIo *io,rg_offset capacity,
                          int key,rg_u8 observed_bank,
                          const PAL_VgaLatchScratch *scratch,PAL_VgaLatchImage *latches)
{
    Banks b;
    PAL_VgaPlaneBanks banks;
    int ok;
    if(!latches) return 0;
    latches->valid=0;
    if(!setup(io,capacity,key,&b,&banks) || b.original!=observed_bank) return 0;
    ok=pal_vga_snapshot_banked_latches(io,&banks,scratch,latches);
    if(b.io->in_port(b.io->cookie,BANK_PORT)!=b.original) ok=0;
    latches->valid=ok!=0;
    return ok;
}
