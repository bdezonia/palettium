/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_planes.h"
#include "et4k_planes.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define N PAL_VGA_PLANE_BYTES
#define TOTAL PAL_VGA_MEMORY_BYTES

typedef struct Mock {
    rg_u8 plane[4][4UL*N], latch[4];
    rg_u8 seq[8], gc[9], seq_index, gc_index, misc;
    unsigned port_io, data_writes;
    unsigned long reads, writes, mode1_writes;
    rg_offset last_addr;
    unsigned pages, bank, original_bank, crtc_index, cr36, bank_writes;
    int alias_bank, fail_select, fail_finish, fail_crtc_select;
    char last_access;
    int fail_setup, fail_cleanup, alias_planes, bad_write;
    int fail_backing, fail_read, fail_latch_repair, bad_dump_repair;
    rg_offset latch_address;
    unsigned scratch_writes;
} Mock;

static Mock m;
static rg_u8 image[4UL*TOTAL], expected[4UL*TOTAL], buf[65535u];
static rg_u8 original_seq[8], original_gc[9], original_latch[4];
static rg_u8 initial_seq_index, initial_gc_index;
static unsigned stores_read, stores_written;

static rg_u8 in_port(void *cookie, unsigned p)
{
    Mock *v = cookie;
    assert(v == &m);
    ++m.port_io;
    switch (p) {
    case 0x3cc: return v->misc;
    case 0x3cd: return (rg_u8)v->bank;
    case 0x3d4: case 0x3b4:
        assert(p == ((v->misc & 1u) ? 0x3d4u : 0x3b4u));
        return (rg_u8)v->crtc_index;
    case 0x3d5: case 0x3b5:
        assert(p == ((v->misc & 1u) ? 0x3d5u : 0x3b5u));
        return (rg_u8)v->cr36;
    case 0x3c4: return v->seq_index;
    case 0x3c5: return v->seq[v->seq_index];
    case 0x3ce: return v->gc_index;
    case 0x3cf: return v->gc[v->gc_index];
    default: assert(!"unexpected input port"); return 0;
    }
}

static void out_port(void *cookie, unsigned p, rg_u8 b)
{
    Mock *v = cookie;
    assert(v == &m);
    ++m.port_io;
    switch (p) {
    case 0x3d4: case 0x3b4:
        assert(p == ((v->misc & 1u) ? 0x3d4u : 0x3b4u));
        if (!(v->fail_crtc_select && b == 0x36u)) v->crtc_index = b;
        return;
    case 0x3cd:
        ++v->bank_writes;
        if (v->fail_select && b == 0x11u) return;
        if (v->fail_finish && b == v->original_bank) return;
        v->bank=b;
        return;
    case 0x3c4:
        assert(b < 8u);
        v->seq_index = b;
        return;
    case 0x3ce:
        assert(b < 9u);
        v->gc_index = b;
        return;
    case 0x3c5:
        ++m.data_writes;
        assert(v->seq_index == 2u || v->seq_index == 4u);
        if (v->seq_index == 4u) {
            if (v->fail_setup && (b & 14u) == 6u) {
                v->fail_setup = 0;
                return;
            }
            if (v->fail_cleanup && b == original_seq[4]) return;
        }
        v->seq[v->seq_index] = b;
        return;
    case 0x3cf:
        ++m.data_writes;
        assert(v->gc_index == 1u || v->gc_index == 3u ||
               v->gc_index == 4u || v->gc_index == 5u ||
               v->gc_index == 6u || v->gc_index == 8u);
        v->gc[v->gc_index] = b;
        return;
    default: assert(!"unexpected clock, register, or extension write");
    }
}

static void check_aperture(unsigned off, unsigned n)
{
    assert(n && (rg_offset)off + n <= N);
    assert((m.misc & 2u) && (m.seq[0] & 3u) == 3u && (m.seq[1] & 0x20u));
    assert((m.seq[4] & 14u) == 6u);
    assert((m.gc[6] & 15u) == 5u);
    assert(!(m.gc[5] & 0x18u));
    assert(!(m.gc[1] & 15u) && !(m.gc[3] & 31u) && m.gc[8] == 255u);
}

static unsigned physical_plane(unsigned p)
{
    return m.alias_planes && p == 3u ? 1u : p;
}

/* VGA read mode 0 selects one byte but every read loads ALL four
 * physical latches. Do not simply model independent plane arrays. */
static rg_offset physical_address(unsigned off, unsigned bank)
{
    assert(bank < m.pages);
    if (m.alias_bank && bank == m.pages-1u) bank=0;
    return (rg_offset)bank*N+off;
}

static int aperture_read(void *cookie, unsigned off, rg_u8 *out, unsigned n)
{
    unsigned p, sel;
    assert(cookie == &m);
    check_aperture(off, n);
    if (m.fail_read && off >= 257u) return 0;
    sel = m.gc[4] & 3u;
    while (n--) {
        for (p = 0; p < 4u; ++p)
            m.latch[p] = m.plane[physical_plane(p)][physical_address(off,m.bank>>4)];
        *out++ = m.latch[sel];
        ++m.reads;
        m.last_access = 'R';
        m.last_addr = (rg_offset)(m.bank>>4)*N+off++;
    }
    return 1;
}

/* VGA write mode 1 copies all selected existing latches; direct mode
 * 0 (full mask/no rotate/set-reset) copies CPU byte, does NOT load any
 * latch. Verification of these on real chip is pending. */
static int aperture_write(void *cookie, unsigned off, const rg_u8 *in, unsigned n)
{
    unsigned p, mask = m.seq[2] & 15u, mode = m.gc[5] & 3u;
    assert(cookie == &m);
    check_aperture(off, n);
    assert(mask && (mode == 0u || mode == 1u));
    while (n--) {
        if ((rg_offset)(m.bank&15u)*N+off == m.latch_address) {
            ++m.scratch_writes;
            /* In latch-enabled restore: four ordinary full-plane writes
             * first, four staging writes, then four final repairs. */
            if (m.fail_latch_repair && m.scratch_writes == 9u)
                return 0;
        }
        for (p = 0; p < 4u; ++p) {
            if (mask & (1u << p)) {
                rg_u8 b = mode == 1u ? m.latch[p] : *in;
                if (m.bad_write && p == 2u && off == 17u) b ^= 1u;
                if (m.bad_dump_repair && mode == 0u &&
                    (rg_offset)(m.bank&15u)*N+off == m.latch_address && m.scratch_writes == 2u) b ^= 1u;
                m.plane[physical_plane(p)][physical_address(off,m.bank&15u)] = b;
            }
        }
        if (mode == 1u) ++m.mode1_writes;
        ++m.writes;
        m.last_access = 'W';
        m.last_addr = (rg_offset)(m.bank&15u)*N+off++;
        ++in;
    }
    return 1;
}

static const PAL_VgaPlaneIo io = {
    { &m, in_port, out_port }, aperture_read, aperture_write
};

static int store_read(void *cookie, rg_offset off, rg_u8 *out, unsigned n)
{
    assert(cookie == image && n && off+n <= m.pages*TOTAL);
    ++stores_read;
    if (m.fail_backing && off >= N) return 0;
    memcpy(out, image+off, n);
    return 1;
}

static int store_write(void *cookie, rg_offset off, const rg_u8 *in, unsigned n)
{
    assert(cookie == image && n && off+n <= m.pages*TOTAL);
    ++stores_written;
    if (m.fail_backing && off >= N) return 0;
    memcpy(image+off, in, n);
    return 1;
}

static const RG_VideoStore backing = { image, TOTAL, store_read, store_write };

static void setup(unsigned initial_mode, unsigned address)
{
    unsigned p;
    rg_offset k;
    memset(&m, 0, sizeof(m));
    m.misc = 0x63; m.pages = 1; m.crtc_index = 0x13; m.cr36=0x40;
    m.seq[0] = 3; m.seq[1] = 0x21; m.seq[2] = 0x89;
    m.seq[3] = 0x39; /* font selection must survive */
    m.seq[4] = initial_mode == 0u ? 2u : initial_mode == 1u ? 14u : 6u;
    m.gc[0] = 0x02; m.gc[1] = 0x07; m.gc[2] = 0x0e;
    m.gc[3] = 0x16; m.gc[4] = 0x02;
    m.gc[5] = initial_mode == 0u ? 0x10u : initial_mode == 1u ? 0x40u : 0x0bu;
    m.gc[6] = initial_mode == 0u ? 0x0eu : 5u;
    m.gc[7] = 0x0f; m.gc[8] = 0x33;
    m.seq_index = 3; m.gc_index = 7;
    m.latch_address = address;
    for (p = 0; p < 4u; ++p) {
        /* All bytes of all planes, including non-visible fonts/pages,
         * have distinct patterns. No assumption of free scratch. */
        for (k = 0; k < N; ++k) {
            rg_u8 b = (rg_u8)(k * (p+3u) + (k >> 8) + p * 53u);
            m.plane[p][k] = b;
            expected[p*N+k] = b;
        }
        m.latch[p] = (rg_u8)(0xf5u - p * 29u);
    }
    memcpy(original_seq, m.seq, sizeof(m.seq));
    memcpy(original_gc, m.gc, sizeof(m.gc));
    memcpy(original_latch, m.latch, 4u);
    initial_seq_index = m.seq_index; initial_gc_index = m.gc_index;
    stores_read = stores_written = 0;
}

static void check_mapping(void)
{
    assert(!memcmp(m.seq, original_seq, sizeof(m.seq)));
    assert(!memcmp(m.gc, original_gc, sizeof(m.gc)));
    assert(m.seq_index == initial_seq_index);
    assert(m.gc_index == initial_gc_index);
    assert(m.misc == 0x63);
}

static void check_memory(void)
{
    unsigned p;
    for (p = 0; p < 4u; ++p)
        assert(!memcmp(m.plane[p], expected+p*N, N));
}

static PAL_VgaLatchScratch make_scratch(unsigned address)
{
    PAL_VgaLatchScratch s;
    unsigned p;
    s.address = address;
    for (p = 0; p < 4u; ++p)
        s.original[p] = expected[p*N+address];
    return s;
}

static void memory_only(void)
{
    unsigned mode;
    for (mode = 0; mode < 3u; ++mode) {
        setup(mode, 65535u);
        assert(pal_vga_capture_planes(&io, &backing, buf, 257u, NULL, NULL));
        assert(!memcmp(image, expected, TOTAL));
        assert(m.reads == TOTAL && m.writes == 0);
        assert(memcmp(m.latch, original_latch, 4u)); /* explicitly NOT preserved */
        check_mapping();
        check_memory();
        memset(m.plane, 0, sizeof(m.plane));
        assert(pal_vga_restore_planes(&io, &backing, buf, 65535u, 0, NULL));
        assert(m.writes == TOTAL && m.reads == TOTAL*2UL);
        check_mapping();
        check_memory();
    }
    puts("PASS: all four VGA planes, text/chain-4/planar mapping, full backing and index restoration");
}

static void latch_round_trips(void)
{
    unsigned mode;
    for (mode = 0; mode < 3u; ++mode) {
        unsigned address = mode == 0u ? 0u : mode == 1u ? 65535u : 32769u;
        PAL_VgaLatchScratch s;
        PAL_VgaLatchImage l;
        setup(mode, address);
        s = make_scratch(address);
        assert(pal_vga_capture_planes(&io, &backing, buf, 65535u, &s, &l));
        assert(l.valid && !memcmp(l.bytes, original_latch, 4u));
        assert(!memcmp(m.latch, l.bytes, 4u));
        assert(!memcmp(image, expected, TOTAL));
        assert(m.mode1_writes == 1 && m.reads == TOTAL+12UL);
        assert(m.last_access == 'W' && m.last_addr == address);
        check_memory(); check_mapping();

        memset(m.plane, 0, sizeof(m.plane));
        memset(m.latch, 0, 4u);
        /* A different current layout: transfer restores the mapping at
         * ENTRY, not the captured register image of another client. */
        m.seq[4] = mode == 0u ? 14u : 2u;
        m.gc[5] = mode == 0u ? 0x40u : 0x10u;
        m.gc[6] = mode == 0u ? 5u : 0x0eu;
        memcpy(original_seq, m.seq, sizeof(m.seq));
        memcpy(original_gc, m.gc, sizeof(m.gc));
        m.scratch_writes = 0;
        assert(pal_vga_restore_planes(&io, &backing, buf, 257u, address, &l));
        assert(l.valid && !memcmp(l.bytes, original_latch, 4u));
        assert(!memcmp(m.latch, original_latch, 4u));
        assert(!memcmp(image, expected, TOTAL));
        assert(m.last_access == 'W' && m.last_addr == address);
        check_memory(); check_mapping();
    }
    puts("PASS: latch dump/replay with authoritative scratch, no lost plane bytes and no final latch-changing read");
}

static void failures(void)
{
    PAL_VgaLatchScratch s;
    PAL_VgaLatchImage l;
    RG_VideoStore wrong = backing;
    PAL_VgaPlaneIo read_only = io;

    setup(0, 65535u);
    s = make_scratch(65535u);
    l.valid = 1;
    assert(!pal_vga_capture_planes(&io, &backing, buf, 257u, NULL, &l));
    assert(!l.valid && !m.port_io);
    assert(!pal_vga_capture_planes(&io, &backing, buf, 257u, &s, NULL));
    assert(!m.port_io);
    s.address = N;
    assert(!pal_vga_capture_planes(&io, &backing, buf, 257u, &s, &l));
    assert(!m.port_io);
    wrong.capacity = TOTAL-1;
    assert(!pal_vga_capture_planes(&io, &wrong, buf, 257u, NULL, NULL));
    assert(!m.port_io);
    assert(!pal_vga_restore_planes(&io, &backing, buf, 1u, 0, NULL));
    assert(!m.port_io);
    assert(!pal_vga_restore_planes(&io, &backing, buf, 257u, 0, &l));
    assert(!m.port_io);
    read_only.write = NULL;
    assert(!pal_vga_restore_planes(&read_only, &backing, buf, 257u, 0, NULL));
    assert(!m.port_io);
    m.seq[1] &= 0xdfu;
    assert(!pal_vga_capture_planes(&io, &backing, buf, 257u, NULL, NULL));
    assert(!m.data_writes && !m.reads && !m.writes);
    m.seq[1] = original_seq[1];
    m.seq[0] = 1;
    assert(!pal_vga_capture_planes(&io, &backing, buf, 257u, NULL, NULL));
    assert(!m.data_writes && !m.reads && !m.writes);
    m.seq[0] = original_seq[0];
    m.misc &= 0xfdu;
    assert(!pal_vga_capture_planes(&io, &backing, buf, 257u, NULL, NULL));
    assert(!m.data_writes && !m.reads && !m.writes);

    setup(0, 65535u);
    m.fail_setup = 1;
    assert(!pal_vga_capture_planes(&io, &backing, buf, 257u, NULL, NULL));
    assert(!m.reads && !m.writes);
    check_mapping(); check_memory();
    setup(0, 65535u);
    m.fail_cleanup = 1;
    assert(!pal_vga_capture_planes(&io, &backing, buf, 257u, NULL, NULL));
    assert(m.reads == TOTAL && m.seq[4] != original_seq[4]);
    assert(m.seq[2] == original_seq[2] && m.seq_index == initial_seq_index);
    check_memory();

    setup(1, 65535u);
    s = make_scratch(65535u);
    m.fail_backing = 1;
    assert(!pal_vga_capture_planes(&io, &backing, buf, 257u, &s, &l));
    assert(!l.valid && !memcmp(m.latch, original_latch, 4u));
    check_memory(); check_mapping();

    setup(1, 65535u);
    s = make_scratch(65535u);
    m.bad_dump_repair = 1;
    assert(!pal_vga_capture_planes(&io, &backing, buf, 257u, &s, &l));
    assert(!l.valid && m.reads == 8u && !stores_written);
    check_memory(); check_mapping(); /* best-effort repair worked */

    setup(2, 0u);
    m.fail_read = 1;
    assert(!pal_vga_capture_planes(&io, &backing, buf, 257u, NULL, NULL));
    assert(m.reads == 257u);
    check_mapping(); check_memory();

    setup(0, 65535u);
    s = make_scratch(65535u);
    assert(pal_vga_capture_planes(&io, &backing, buf, 257u, &s, &l));
    m.fail_backing = 1;
    m.port_io = 0;
    assert(!pal_vga_restore_planes(&io, &backing, buf, 257u, 65535u, &l));
    assert(!m.port_io); /* target scratch preflight fails before hardware */
    m.fail_backing = 0;
    m.bad_write = 1;
    assert(!pal_vga_restore_planes(&io, &backing, buf, 257u, 65535u, &l));
    check_mapping();
    m.bad_write = 0;
    m.alias_planes = 1;
    assert(!pal_vga_restore_planes(&io, &backing, buf, 257u, 65535u, &l));
    check_mapping();
    m.alias_planes = 0;
    m.scratch_writes = 0;
    m.fail_latch_repair = 1;
    assert(!pal_vga_restore_planes(&io, &backing, buf, 257u, 65535u, &l));
    assert(l.valid);
    check_mapping();
    puts("PASS: aperture, mapping, store, plane alias, corruption and latch scratch failures fail closed");
}


static RG_VideoStore et_setup(unsigned pages, unsigned mode)
{
    RG_VideoStore store = backing;
    rg_offset k, size = pages*N;
    unsigned p;
    setup(mode, 0);
    m.pages=pages;
    m.original_bank = pages>1u ? (pages-1u)<<4 : 0;
    m.bank=m.original_bank;
    m.latch_address=size-1;
    store.capacity=pages*TOTAL;
    for(p=0;p<4u;++p)
        for(k=0;k<size;++k) {
            rg_u8 b=(rg_u8)(k*(p+1u)+(k>>8)+(k>>16)*41u+p*53u);
            m.plane[p][k]=expected[p*size+k]=b;
        }
    return store;
}
static void check_et_memory(void)
{
    unsigned p;
    for(p=0;p<4u;++p)
        assert(!memcmp(m.plane[p], expected+p*m.pages*N, m.pages*N));
}
static void check_et_mapping(void)
{
    assert(!memcmp(m.seq, original_seq, sizeof(m.seq)));
    assert(!memcmp(m.gc, original_gc, sizeof(m.gc)));
    assert(m.seq_index==initial_seq_index && m.gc_index==initial_gc_index);
    assert(m.bank==m.original_bank && m.crtc_index==0x13 && m.cr36==0x40);
}
static PAL_VgaLatchScratch et_scratch(void)
{
    PAL_VgaLatchScratch s;
    unsigned p;
    s.address=m.latch_address;
    for(p=0;p<4u;++p) s.original[p]=expected[p*m.pages*N+s.address];
    return s;
}
static void et_round_trips(void)
{
    unsigned pages,mode;
    for(pages=1;pages<=4;pages*=2)
        for(mode=0;mode<3u;++mode) {
            RG_VideoStore store=et_setup(pages,mode);
            PAL_VgaLatchScratch s=et_scratch();
            PAL_VgaLatchImage l;
            if(mode==2u) m.misc=0x62; /* mono CRTC selection */
            assert(et4k_capture_planes(&io,store.capacity,1,&store,buf,257u,&s,&l));
            assert(l.valid && !memcmp(l.bytes,original_latch,4));
            assert(!memcmp(m.latch,l.bytes,4));
            assert(!memcmp(image,expected,store.capacity));
            assert(m.last_access=='W' && m.last_addr==s.address);
            check_et_memory(); check_et_mapping();
            memset(m.plane,0,sizeof(m.plane));
            memset(m.latch,0,4);
            assert(et4k_restore_planes(&io,store.capacity,1,&store,buf,65535u,s.address,&l));
            assert(!memcmp(m.latch,l.bytes,4));
            assert(m.last_access=='W' && m.last_addr==s.address);
            check_et_memory(); check_et_mapping();
        }
    puts("PASS: ET4000AX 256/512/1024KiB banked plane images, full-plane offsets, latch preservation and mapping cleanup");
}
static void et_failures(void)
{
    RG_VideoStore store=et_setup(4,0);
    PAL_VgaLatchScratch s=et_scratch();
    PAL_VgaLatchImage l;
    l.valid=1;
    assert(!et4k_capture_planes(&io,store.capacity,0,&store,buf,257u,&s,&l));
    assert(!l.valid && !m.port_io);
    assert(!et4k_capture_planes(&io,786432UL,1,&store,buf,257u,&s,&l));
    assert(!m.port_io);
    m.cr36=0x50;
    assert(!et4k_capture_planes(&io,store.capacity,1,&store,buf,257u,&s,&l));
    assert(!m.bank_writes && !m.reads && !m.writes);
    m.cr36=0x60;
    assert(!et4k_capture_planes(&io,store.capacity,1,&store,buf,257u,&s,&l));
    assert(!m.bank_writes && !m.reads && !m.writes);
    m.cr36=0x40; m.fail_crtc_select=1;
    assert(!et4k_capture_planes(&io,store.capacity,1,&store,buf,257u,&s,&l));
    assert(m.crtc_index==0x13 && !m.bank_writes);
    m.fail_crtc_select=0;
    m.fail_select=1;
    assert(!et4k_capture_planes(&io,store.capacity,1,&store,buf,257u,&s,&l));
    assert(!l.valid && !memcmp(m.latch,original_latch,4));
    check_et_mapping(); check_et_memory();
    m.fail_select=0;
    assert(et4k_capture_planes(&io,store.capacity,1,&store,buf,257u,&s,&l));
    m.alias_bank=1;
    assert(!et4k_restore_planes(&io,store.capacity,1,&store,buf,257u,s.address,&l));
    check_et_mapping();
    store=et_setup(2,1); s=et_scratch(); m.fail_finish=1;
    assert(!et4k_capture_planes(&io,store.capacity,1,&store,buf,257u,&s,&l));
    assert(!l.valid && m.bank!=m.original_bank);
    assert(!memcmp(m.seq,original_seq,sizeof(m.seq)) && !memcmp(m.gc,original_gc,sizeof(m.gc)));
    check_et_memory();
    puts("PASS: ET4000AX unsupported mapping/key, refused bank/selector, bank alias and bank restoration failure");
}

int main(void)
{
    memory_only();
    latch_round_trips();
    failures();
    et_round_trips();
    et_failures();
    return 0;
}
