/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_state.h"
#include "vga_access.h"
#include "et4k_state.h"
#include "et4k_context.h"
#include "vga_memory.h"
#include "vga_guest_memory.h"
#include "vga_guest_ports.h"
#include "vga_timing.h"
#include "vga_guest_profile.h"
#include "et4k_guest_vm.h"
#include "rg_video_vm.h"
#include "rg_video_map.h"
#include "vga_text_seed.h"
#include "vga_vm_storage.h"
#include "pal_vmm_io.h"
#include "pal_vmm_page.h"
#include "pal_vdd_entry.h"
#include "pal_vdd_fence.h"
#include "pal_vdd_bus.h"
#include "pal_vdd_page_route.h"
#include "pal_vdd_aperture.h"
#include "pal_vdd_pm.h"
#include "../windows/win31/pal_pm_client.h"
#include "et4k_resource_ports.h"
#include "et4k_guest_ports.h"
#include "et4k_memory.h"
#include "rg_video_owner.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

#define BANK_SIZE 65536UL
#define MAX_VRAM 1048576UL

typedef struct Mock {
    rg_u8 misc, feature, seq_index, crtc_index, gc_index, attr_index;
    rg_u8 seq[8], crtc[64], gc[9], attr[32], dac[256 * 3], mask, bank;
    unsigned ac_data, dac_read, dac_pos;
    unsigned buffered_dac, drop_dac_address, bad_dac_state, drop_ext_select;
    rg_u8 rgb[3];
    unsigned long io_count, data_writes, aperture_reads, aperture_writes;
    unsigned long bank_writes, block_reads, block_writes;
    unsigned drop_misc, drop_unlock, drop_gc, bad_dac, bank_fail, alias, drop_final_bank;
    rg_offset capacity;
    rg_u8 vram[MAX_VRAM];
    rg_u8 plane[4][4UL*BANK_SIZE], latch[4];
    unsigned context_pages, context_et, key, key_count, drop_unblank;
} Mock;

static Mock m;
static rg_u8 backing_bytes[MAX_VRAM], scratch_bytes[65535];
static unsigned corrupt_write, fail_store, store_reads, store_writes;

static unsigned crtc_port(void)
{
    return (m.misc & 1u) ? 0x3d4u : 0x3b4u;
}

static rg_u8 mock_in(void *cookie, unsigned port)
{
    Mock *v = cookie;
    assert(v == &m);
    ++v->io_count;
    if (port == crtc_port()) return v->crtc_index;
    if (port == crtc_port() + 1u) return v->crtc[v->crtc_index];
    if (port == crtc_port() + 6u) {
        v->ac_data = 0;
        return 0;
    }
    switch (port) {
    case 0x3cc: return v->misc;
    case 0x3ca: return v->feature;
    case 0x3c4: return v->seq_index;
    case 0x3c5: return v->seq[v->seq_index];
    case 0x3ce: return v->gc_index;
    case 0x3cf: return v->gc[v->gc_index];
    case 0x3c0: return v->attr_index;
    case 0x3c1:
        assert(v->seq[1] & 0x20u);
        assert(!(v->attr_index & 0x20u));
        return v->attr[v->attr_index & 31u];
    case 0x3c6: return v->mask;
    case 0x3c7: return (rg_u8)(v->bad_dac_state ? 1u : v->dac_read ? 3u : 0u);
    case 0x3c8: return (rg_u8)(v->dac_pos / 3u);
    case 0x3c9: {
        rg_u8 b;
        assert(v->dac_read && (v->seq[1] & 0x20u));
        b = v->dac[v->dac_pos];
        v->dac_pos = (v->dac_pos + 1) % 768u;
        return v->bad_dac ? 0xffu : b;
    }
    case 0x3cd: return v->bank;
    default: assert(!"wrong I/O port"); return 0;
    }
}

static void mock_out(void *cookie, unsigned port, rg_u8 value)
{
    Mock *v = cookie;
    assert(v == &m);
    ++v->io_count;
    if (port == crtc_port()) {
        assert(value < 64u);
        if(!v->drop_ext_select || value!=0x36u) v->crtc_index = value;
        return;
    }
    if (port == crtc_port() + 1u) {
        ++v->data_writes;
        assert(v->seq[1] & 0x20u);
        assert(v->crtc_index <= 0x18u); /* no extension writes */
        if (v->crtc_index < 8u && (v->crtc[0x11] & 0x80u)) return;
        if (v->crtc_index == 0x11u && !(value & 0x80u) && v->drop_unlock) return;
        v->crtc[v->crtc_index] = value;
        return;
    }
    if (port == crtc_port() + 6u) {
        ++v->data_writes;
        v->feature = value;
        return;
    }
    switch (port) {
    case 0x3c2:
        ++v->data_writes;
        assert((v->seq[0] & 3u) == 1u && (v->seq[1] & 0x20u));
        if (!v->drop_misc) v->misc = value;
        break;
    case 0x3c4:
        assert(value < 8u);
        v->seq_index = value;
        break;
    case 0x3c5:
        ++v->data_writes;
        assert(v->seq_index < 5u);
        if (v->seq_index == 1u && ((v->seq[1] ^ value) & ~0x20u))
            assert((v->seq[0] & 3u) == 1u);
        if(v->context_pages && v->seq_index==0u && (value&3u)==1u) v->key=0;
        if(v->drop_unblank && v->seq_index==1u && !(value&0x20u)) break;
        v->seq[v->seq_index] = value;
        break;
    case 0x3ce:
        assert(value < 9u);
        v->gc_index = value;
        break;
    case 0x3cf:
        ++v->data_writes;
        assert(v->seq[1] & 0x20u);
        if (!v->drop_gc || v->gc_index != 8u)
            v->gc[v->gc_index] = value;
        break;
    case 0x3c0:
        if (v->ac_data) {
            ++v->data_writes;
            assert((v->seq[1] & 0x20u) && !(v->attr_index & 0x20u));
            assert((v->attr_index & 31u) <= 0x14u);
            v->attr[v->attr_index & 31u] = value;
        } else {
            v->attr_index = (rg_u8)(value & 63u);
        }
        v->ac_data = !v->ac_data;
        break;
    case 0x3c7:
        if (v->drop_dac_address) break;
        v->dac_read = 1;
        v->dac_pos = value * 3u;
        break;
    case 0x3c8:
        if (v->drop_dac_address) break;
        v->dac_read = 0;
        v->dac_pos = value * 3u;
        break;
    case 0x3c6:
        ++v->data_writes;
        assert(v->seq[1] & 0x20u);
        v->mask = value;
        break;
    case 0x3c9:
        ++v->data_writes;
        assert(!v->dac_read && (v->seq[1] & 0x20u) && value < 64u);
        if(v->buffered_dac) {
            v->rgb[v->dac_pos % 3u] = value;
            if(v->dac_pos % 3u == 2u) memcpy(v->dac+v->dac_pos-2u,v->rgb,3);
        } else v->dac[v->dac_pos] = value;
        v->dac_pos = (v->dac_pos + 1) % 768u;
        break;
    case 0x3cd:
        if(v->context_et) assert(v->key);
        ++v->bank_writes;
        if ((!v->bank_fail || value != 0x11u) &&
            (!v->drop_final_bank || value != 0x23u))
            v->bank = value;
        break;
    default: assert(!"unexpected/dangerous I/O write");
    }
}

static const PAL_VgaPaletteIo io = { &m, mock_in, mock_out };

static void seed(unsigned n)
{
    unsigned i;
    memset(&m, 0, sizeof(m));
    m.misc = (rg_u8)(0x62u | (n & 1u));
    m.feature = (rg_u8)(n & 3u);
    m.seq_index = 3;
    m.crtc_index = 0x18;
    m.gc_index = 6;
    m.attr_index = (rg_u8)((n & 1u ? 0x20u : 0u) | 0x12u);
    for (i = 0; i < 8u; ++i) m.seq[i] = (rg_u8)(n + i);
    m.seq[0] = 3;
    m.seq[1] &= 0xdfu;
    for (i = 0; i < 64u; ++i) m.crtc[i] = (rg_u8)(i * n + 3);
    m.crtc[0x11] |= 0x80u;
    for (i = 0; i < 9u; ++i) m.gc[i] = (rg_u8)(i + n * 2u);
    for (i = 0; i < 32u; ++i) m.attr[i] = (rg_u8)(i + n);
    for (i = 0; i < 768u; ++i) m.dac[i] = (rg_u8)((i * n + 3) & 63u);
    m.mask = (rg_u8)(255u - n);
    m.bank = 0x23;
    m.ac_data = 1; /* test normalization */
    m.dac_read = 1;
    m.dac_pos = 17;
}

static void check_live(const PAL_VgaRegisterState *s, int blank)
{
    assert(s->misc == m.misc && s->feature == m.feature);
    assert(s->seq_index == m.seq_index && s->gc_index == m.gc_index);
    assert(s->crtc_index == m.crtc_index && s->attr_index == m.attr_index);
    assert(s->seq[0] == m.seq[0]);
    assert((rg_u8)(s->seq[1] | (blank ? 0x20u : 0u)) == m.seq[1]);
    assert(!memcmp(s->seq + 2, m.seq + 2, 3));
    assert(!memcmp(s->crtc, m.crtc, sizeof(s->crtc)));
    assert(!memcmp(s->gc, m.gc, sizeof(s->gc)));
    assert(!memcmp(s->attr, m.attr, sizeof(s->attr)));
    assert(!memcmp(s->dac, m.dac, sizeof(s->dac)));
    assert(s->pel_mask == m.mask);
    assert(!m.ac_data && !m.dac_read && !m.dac_pos);
}

static void registers(void)
{
    PAL_VgaRegisterState a, b, verify;
    rg_u8 extension[6], seq6, seq7, attr16;
    unsigned long count;
    seed(1); /* color */
    assert(pal_vga_register_capture(&io, &a) && a.valid);
    check_live(&a, 0);
    assert(m.data_writes == 2); /* only temporary screen blanking */
    seed(2); /* monochrome, different PAS/index, palette, registers */
    assert(pal_vga_register_capture(&io, &b) && b.valid);
    check_live(&b, 0);
    memcpy(extension, m.crtc + 0x32, sizeof(extension));
    seq6 = m.seq[6]; seq7 = m.seq[7]; attr16 = m.attr[0x16];
    assert(pal_vga_register_restore(&io, &a, 1, &verify));
    check_live(&a, 1);
    assert(!memcmp(extension, m.crtc + 0x32, sizeof(extension)));
    assert(m.seq[6] == seq6 && m.seq[7] == seq7 && m.attr[0x16] == attr16);
    assert(m.bank == 0x23);
    assert(pal_vga_register_restore(&io, &a, 0, &verify));
    check_live(&a, 0);
    assert(pal_vga_register_restore(&io, &b, 0, &verify));
    check_live(&b, 0);
    assert(!m.aperture_reads && !m.aperture_writes && !m.bank_writes);

    count = m.io_count;
    assert(!pal_vga_register_restore(&io, &a, 0, &a));
    a.valid = 0;
    assert(!pal_vga_register_restore(&io, &a, 0, &verify));
    assert(m.io_count == count);
    a.valid = 1;
    m.drop_misc = 1;
    assert(!pal_vga_register_restore(&io, &a, 0, &verify));
    assert(m.misc == b.misc && (m.seq[1] & 0x20u) && m.seq[0] == 3);
    seed(2);
    m.drop_unlock = 1;
    assert(!pal_vga_register_restore(&io, &a, 0, &verify));
    assert(m.seq[1] & 0x20u);
    seed(2);
    m.drop_gc = 1;
    assert(!pal_vga_register_restore(&io, &a, 0, &verify));
    assert(m.seq[1] & 0x20u);
    seed(2);
    m.bad_dac = 1;
    assert(!pal_vga_register_capture(&io, &verify) && !verify.valid);
    assert(!(m.seq[1] & 0x20u));
    seed(2);
    m.seq[0] = 1;
    assert(!pal_vga_register_capture(&io, &verify) && !verify.valid);
    assert(m.data_writes == 0);
    puts("PASS: VGA normalized register/DAC images, CRTC protection, color/mono, blanked replay and verification failures");
}

static void extensions(void)
{
    ET4K_ExtRegisters snapshot;
    unsigned long count;
    seed(2);
    count = m.io_count;
    assert(!et4k_capture_extensions(&io, &snapshot, 0) && !snapshot.valid);
    assert(m.io_count == count);
    assert(!et4k_capture_extensions(&io, &snapshot, 1) && !snapshot.valid);
    m.seq[1] |= 0x20u;
    assert(et4k_capture_extensions(&io, &snapshot, 1) && snapshot.valid);
    assert(!memcmp(snapshot.crtc32_37, m.crtc + 0x32, 6));
    assert(!memcmp(snapshot.seq6_7, m.seq + 6, 2));
    assert(snapshot.attr16 == m.attr[0x16] && snapshot.bank == m.bank);
    assert(!m.data_writes && !m.bank_writes);
    assert(m.seq_index == 3 && m.gc_index == 6 && m.crtc_index == 0x18);
    assert(m.attr_index == 0x12 && !m.ac_data);
    puts("PASS: ET4000AX extension inventory requires explicit access and writes no configuration");
}

static void extension_bank_restore(void)
{
    ET4K_ExtRegisters a;
    unsigned i;
    unsigned long count,writes;
    seed(2); /* mono */
    m.seq[1]|=0x20u;
    m.crtc[0x36]=0x43;
    m.bank=0x11;
    assert(et4k_capture_extensions(&io,&a,1));
    m.bank=0x23;
    assert(et4k_restore_extension_bank(&io,&a,1));
    assert(m.bank==0x11 && m.bank_writes==1 && !m.data_writes);
    count=m.io_count;
    assert(!et4k_restore_extension_bank(&io,&a,0) && m.io_count==count);
    a.valid=0;
    assert(!et4k_restore_extension_bank(&io,&a,1) && m.io_count==count);
    a.valid=1;
    a.crtc32_37[4]=0x53;
    assert(!et4k_restore_extension_bank(&io,&a,1) && m.io_count==count);
    a.crtc32_37[4]=0x43;
    m.bank=0x23;
    writes=m.bank_writes;
    for(i=0;i<6;++i) {
        m.crtc[0x32+i]^=1;
        assert(!et4k_restore_extension_bank(&io,&a,1));
        m.crtc[0x32+i]^=1;
    }
    for(i=0;i<2;++i) {
        m.seq[6+i]^=1;
        assert(!et4k_restore_extension_bank(&io,&a,1));
        m.seq[6+i]^=1;
    }
    m.attr[0x16]^=1;
    assert(!et4k_restore_extension_bank(&io,&a,1));
    m.attr[0x16]^=1;
    assert(m.bank==0x23 && m.bank_writes==writes && !m.data_writes);
    m.drop_ext_select=1;
    assert(!et4k_restore_extension_bank(&io,&a,1));
    assert(m.bank_writes==writes && m.crtc_index==0x18);
    m.drop_ext_select=0;
    m.bank_fail=1;
    assert(!et4k_restore_extension_bank(&io,&a,1));
    assert(m.bank==0x23 && m.bank_writes==writes+2 && !m.data_writes);
    assert((m.seq[1]&0x20u) && !m.ac_data);
    puts("PASS: compatible ET4000AX extension inventory gates verified bank replay; all configuration differences refused");
}

static rg_offset physical(unsigned pos, int writing)
{
    unsigned bank = writing ? (m.bank & 15u) : (m.bank >> 4);
    rg_offset addr;
    assert(pos < BANK_SIZE);
    if (m.alias) bank %= 2;
    addr = (rg_offset)bank * BANK_SIZE + pos;
    assert(addr < m.capacity);
    return addr;
}

static rg_u8 mem_read(void *cookie, unsigned pos)
{
    assert(cookie == &m);
    ++m.aperture_reads;
    return m.vram[physical(pos, 0)];
}

static void mem_write(void *cookie, unsigned pos, rg_u8 val)
{
    assert(cookie == &m);
    ++m.aperture_writes;
    if (corrupt_write && pos == 17u) val ^= 1u;
    m.vram[physical(pos, 1)] = val;
}

static void mem_read_block(void *cookie, unsigned pos, rg_u8 *buf, unsigned n)
{
    assert(n && (rg_offset)pos + n <= BANK_SIZE);
    ++m.block_reads;
    while (n--) *buf++ = mem_read(cookie, pos++);
}

static void mem_write_block(void *cookie, unsigned pos, const rg_u8 *buf, unsigned n)
{
    assert(n && (rg_offset)pos + n <= BANK_SIZE);
    ++m.block_writes;
    while (n--) mem_write(cookie, pos++, *buf++);
}

static int read_store(void *cookie, rg_offset off, rg_u8 *buf, unsigned n)
{
    assert(cookie == backing_bytes && n && off + n <= m.capacity);
    ++store_reads;
    if (fail_store && off >= BANK_SIZE) return 0;
    memcpy(buf, backing_bytes + off, n);
    return 1;
}

static int write_store(void *cookie, rg_offset off, const rg_u8 *buf, unsigned n)
{
    assert(cookie == backing_bytes && n && off + n <= m.capacity);
    ++store_writes;
    if (fail_store && off >= BANK_SIZE) return 0;
    memcpy(backing_bytes + off, buf, n);
    return 1;
}

static void setup_packed(ET4K_State *s, RG_VideoStore *store,
                         rg_offset capacity, int block)
{
    rg_offset i;
    seed(1);
    memset(s, 0, sizeof(*s));
    m.capacity = s->capacity = capacity;
    m.seq[0] = 3; m.seq[1] = 0x20; m.seq[2] = 15; m.seq[4] = 14;
    m.gc[1] = 0; m.gc[3] = 0; m.gc[5] = 0x40; m.gc[6] = 5; m.gc[8] = 255;
    s->io.cookie = &m;
    s->io.in_port = mock_in; s->io.out_port = mock_out;
    s->io.mem_read = mem_read; s->io.mem_write = mem_write;
    if (block) {
        s->io.mem_read_block = mem_read_block;
        s->io.mem_write_block = mem_write_block;
    }
    s->bank_valid = 1;
    s->read_bank = 9; s->write_bank = 7; /* deliberately stale */
    store->cookie = backing_bytes;
    store->capacity = capacity;
    store->read = read_store; store->write = write_store;
    for (i = 0; i < capacity; ++i)
        m.vram[i] = (rg_u8)(i * 3UL + (i >> 16) * 17UL);
    corrupt_write = fail_store = store_reads = store_writes = 0;
}

static void check_bank(const ET4K_State *s)
{
    assert(m.bank == 0x23 && !s->bank_valid);
    assert(s->read_bank == 2u && s->write_bank == 3u);
    assert(m.seq_index == 3 && m.gc_index == 6 && !m.data_writes);
}

static void vram(void)
{
    ET4K_State s;
    RG_VideoStore store;
    rg_offset cap;
    unsigned chunk;
    unsigned long count;
    for (cap = 262144UL; cap <= MAX_VRAM; cap *= 2UL) {
        chunk = cap == 262144UL ? 257u : 65535u;
        setup_packed(&s, &store, cap, cap != 262144UL);
        assert(et4k_capture_vram(&s, &store, scratch_bytes, chunk));
        assert(!memcmp(backing_bytes, m.vram, cap));
        check_bank(&s);
        assert(m.aperture_reads == cap && !m.aperture_writes);
        memset(m.vram, 0, cap);
        assert(et4k_restore_vram(&s, &store, scratch_bytes, chunk));
        assert(!memcmp(backing_bytes, m.vram, cap));
        assert(m.aperture_reads == cap * 2UL && m.aperture_writes == cap);
        check_bank(&s);
        assert((m.block_reads != 0) == (cap != 262144UL));
        assert((m.block_writes != 0) == (cap != 262144UL));
    }

    setup_packed(&s, &store, 262144UL, 0);
    count = m.io_count;
    assert(!et4k_capture_vram(&s, &store, scratch_bytes, 0));
#if UINT_MAX > 65535UL
    assert(!et4k_capture_vram(&s, &store, scratch_bytes, 65536u));
    assert(!et4k_restore_vram(&s, &store, scratch_bytes, 65536u));
#endif
    store.capacity--;
    assert(!et4k_capture_vram(&s, &store, scratch_bytes, 257));
    assert(m.io_count == count);
    ++store.capacity;
    m.gc[5] = 0; /* wrong layout: no aperture access or bank changes */
    assert(!et4k_capture_vram(&s, &store, scratch_bytes, 257));
    assert(!m.aperture_reads && !m.bank_writes);
    setup_packed(&s, &store, 262144UL, 0);
    m.bank_fail = 1;
    assert(!et4k_capture_vram(&s, &store, scratch_bytes, 257));
    assert(m.aperture_reads == BANK_SIZE);
    check_bank(&s);
    setup_packed(&s, &store, 262144UL, 0);
    m.drop_final_bank = 1;
    assert(!et4k_capture_vram(&s, &store, scratch_bytes, 257));
    assert(!s.bank_valid && m.bank != 0x23);
    assert(m.aperture_reads == 262144UL);
    setup_packed(&s, &store, 262144UL, 0);
    fail_store = 1;
    assert(!et4k_capture_vram(&s, &store, scratch_bytes, 257));
    check_bank(&s);
    fail_store = 0;
    assert(et4k_capture_vram(&s, &store, scratch_bytes, 257));
    fail_store = 1;
    assert(!et4k_restore_vram(&s, &store, scratch_bytes, 257));
    check_bank(&s);
    fail_store = 0;
    corrupt_write = 1;
    assert(!et4k_restore_vram(&s, &store, scratch_bytes, 257));
    check_bank(&s);
    corrupt_write = 0;
    m.alias = 1;
    assert(!et4k_restore_vram(&s, &store, scratch_bytes, 257));
    check_bank(&s);
    puts("PASS: full packed ET4000AX banked 256/512/1024KiB transfer, cache reconciliation, storage/mapping/alias failures");
}


/* Only guest transactions go to the shadow. The register snapshot and
 * replay perform independent physical I/O without updating it. */
static void guest_out(PAL_VgaAccessState *s, unsigned p, rg_u8 b)
{
    mock_out(&m,p,b);
    pal_vga_access_observe(s,p,1,b);
}
static rg_u8 guest_in(PAL_VgaAccessState *s, unsigned p)
{
    rg_u8 b=mock_in(&m,p);
    pal_vga_access_observe(s,p,0,b);
    return b;
}

static void access_roundtrips(void)
{
    PAL_VgaRegisterState baseline, snapshot, verify;
    PAL_VgaAccessState phase, retained;
    rg_u8 palette[768], wanted[3]={7,49,23};
    unsigned board,reading,component,ac,buffered,status,i;
    for(buffered=0;buffered<2;++buffered)
        for(board=0;board<2;++board)
            for(reading=0;reading<2;++reading)
                for(component=0;component<3;++component)
                    for(ac=0;ac<2;++ac) {
                        seed(board+1);
                        m.buffered_dac=buffered;
                        m.seq[1]|=0x20u;
                        assert(pal_vga_register_capture(&io,&baseline));
                        assert(pal_vga_access_seed(&phase,&baseline));
                        status=crtc_port()+6u;
                        (void)guest_in(&phase,status);
                        guest_out(&phase,0x3c0,0x13);
                        if(!ac) (void)guest_in(&phase,status);
                        guest_out(&phase,reading?0x3c7:0x3c8,255);
                        for(i=0;i<component;++i) {
                            if(reading) (void)guest_in(&phase,0x3c9);
                            else guest_out(&phase,0x3c9,wanted[i]);
                        }
                        assert(pal_vga_access_ready(&phase) &&
                               phase.attr_data==ac && phase.dac_component==component &&
                               phase.dac_index==255 && phase.dac_read==reading);
                        memcpy(palette,m.dac,sizeof(palette));
                        retained=phase;
                        assert(pal_vga_access_capture(&io,&phase,&snapshot));
                        assert(!memcmp(snapshot.dac,palette,sizeof(palette)));
                        assert(!memcmp(&phase,&retained,sizeof(phase)));
                        assert(!m.ac_data && !m.dac_read && !m.dac_pos);

                        seed(7); /* a different owner clobbers hardware */
                        m.buffered_dac=buffered;
                        assert(pal_vga_register_restore(&io,&snapshot,1,&verify));
                        assert(pal_vga_access_replay(&io,&phase,&snapshot));
                        assert(m.ac_data==ac && m.dac_read==reading &&
                               m.dac_pos==765u+component);
                        assert(!memcmp(&phase,&retained,sizeof(phase)));
                        assert(!memcmp(snapshot.dac,palette,sizeof(palette)));
                        assert(!memcmp(m.dac,palette,sizeof(palette)));
                        /* Resume actual transactions as the guest would.
                         * RGB completion must preserve the original prefix,
                         * even for a DAC committing only whole triplets. */
                        for(i=component;i<3;++i) {
                            if(reading) assert(guest_in(&phase,0x3c9)==palette[765+i]);
                            else guest_out(&phase,0x3c9,wanted[i]);
                        }
                        assert(m.dac_pos==0 && phase.dac_index==0 && !phase.dac_component);
                        if(!reading) assert(!memcmp(m.dac+765,wanted,3));
                        if(!ac) guest_out(&phase,0x3c0,0x13);
                        guest_out(&phase,0x3c0,0x05);
                        assert(m.attr[0x13]==5 && !m.ac_data && !phase.attr_data);
                        assert(pal_vga_access_ready(&phase));
                    }
    puts("PASS: tracked AC/DAC partial phases survive capture, owner change and replay (48 immediate/buffered cases, RGB wrap)");
}

static void access_failures(void)
{
    PAL_VgaAccessState a;
    PAL_VgaRegisterState r, snapshot;
    unsigned long count, writes;
    pal_vga_access_invalidate(&a);
    assert(!pal_vga_access_ready(&a));
    pal_vga_access_observe(&a,0x3c0,1,0x13);
    pal_vga_access_observe(&a,0x3da,0,0);
    assert(!pal_vga_access_ready(&a));
    pal_vga_access_observe(&a,0x3cc,0,0x62);
    pal_vga_access_observe(&a,0x3da,0,0); /* inactive color port */
    assert(!(a.known & PAL_VGA_KNOWN_AC));
    pal_vga_access_observe(&a,0x3ba,0,0);
    pal_vga_access_observe(&a,0x3c0,0,0x23);
    pal_vga_access_observe(&a,0x3c8,1,255);
    assert(pal_vga_access_ready(&a));
    pal_vga_access_observe(&a,0x3c9,1,0xfe);
    assert(a.dac_component==1 && a.pending[0]==62);
    pal_vga_access_observe(&a,0x3c9,0,5); /* wrong direction */
    assert(!pal_vga_access_ready(&a));
    pal_vga_access_observe(&a,0x3c7,1,42);
    assert(pal_vga_access_ready(&a));
    pal_vga_access_observe(&a,0x3c9,0,5);
    pal_vga_access_observe(&a,0x3c8,0,99); /* not read cursor */
    assert(a.dac_component==1 && a.dac_index==42);
    pal_vga_access_observe(&a,0x3c7,0,0); /* disagrees with read cycle */
    assert(!pal_vga_access_ready(&a));
    pal_vga_access_observe(&a,0x3c8,1,8);
    pal_vga_access_observe(&a,0x3c8,0,7);
    assert(!pal_vga_access_ready(&a));

    seed(1);
    m.seq[1]|=0x20u;
    assert(pal_vga_register_capture(&io,&r));
    assert(pal_vga_access_seed(&a,&r));
    count=m.io_count;
    pal_vga_access_invalidate(&a);
    snapshot.valid=1;
    assert(!pal_vga_access_capture(&io,&a,&snapshot));
    assert(!snapshot.valid && m.io_count==count);
    assert(!pal_vga_access_replay(&io,&a,&r) && m.io_count==count);
    assert(pal_vga_access_seed(&a,&r));
    m.bad_dac_state=1;
    writes=m.data_writes;
    assert(!pal_vga_access_capture(&io,&a,&snapshot));
    assert(!snapshot.valid && m.data_writes==writes);
    m.bad_dac_state=0;
    a.attr_index^=1;
    assert(!pal_vga_access_capture(&io,&a,&snapshot));
    assert(m.data_writes==writes);
    assert(!pal_vga_access_replay(&io,&a,&r));
    assert(pal_vga_access_seed(&a,&r));
    m.seq[1]&=0xdfu;
    assert(!pal_vga_access_replay(&io,&a,&r));
    assert(m.data_writes==writes);
    m.seq[1]|=0x20u;
    guest_out(&a,0x3c7,42);
    (void)guest_in(&a,0x3c9);
    assert(pal_vga_access_capture(&io,&a,&snapshot));
    assert(pal_vga_register_restore(&io,&snapshot,1,&r));
    m.dac[42*3]^=1;
    assert(!pal_vga_access_replay(&io,&a,&snapshot));
    assert(m.seq[1]&0x20u);
    assert(pal_vga_register_restore(&io,&snapshot,1,&r));
    assert(pal_vga_access_seed(&a,&snapshot));
    a.dac_index=53;
    m.drop_dac_address=1;
    assert(!pal_vga_access_replay(&io,&a,&snapshot));
    assert(m.seq[1]&0x20u);
    puts("PASS: unknown/lost hidden state, wrong DAC direction, active status, mismatched selectors, blank and replay faults");
}


/* Actual composite transaction, real owner manager, independent
 * physical plane/latch model and private per-client backing. */
typedef struct Client {
    RG_VideoContext slot;
    PAL_VgaContextImage image;
    RG_VideoStore store;
    ET4K_ExtRegisters extra;
    rg_u8 bytes[MAX_VRAM];
    int fail_read, fail_write;
} Client;
static Client clients[2];
static RG_VideoOwner owner;
static PAL_VgaContextIo base;
static ET4K_ContextIo extended;
static const PAL_VgaContextIo *binding;
static PAL_VgaAccessState live_access;
static PAL_VgaScratchShadow live_scratch;
static PAL_VgaRegisterState verification;
static rg_u8 transfer_buf[4096];

static int context_key(void *cookie)
{
    assert(cookie==&m && (m.seq[1]&32u) && !m.ac_data);
    m.key=1; ++m.key_count;
    return 1;
}
static rg_offset plane_address(unsigned off,int write)
{
    unsigned page;
    assert(m.seq[1]&32u);
    assert((m.seq[4]&14u)==6u && (m.gc[6]&15u)==5u);
    assert(!(m.gc[5]&0x18u) && !(m.gc[1]&15u) &&
           !(m.gc[3]&31u) && m.gc[8]==255u);
    page=!m.context_et?0u:write?m.bank&15u:m.bank>>4;
    if(m.context_et) assert(m.key);
    assert(page<m.context_pages);
    return page*BANK_SIZE+off;
}
static int context_read(void *cookie,unsigned off,rg_u8 *buf,unsigned n)
{
    rg_offset pos=plane_address(off,0);
    unsigned p;
    assert(cookie==&m && n && (rg_offset)off+n<=BANK_SIZE);
    while(n--) {
        for(p=0;p<4u;++p) m.latch[p]=m.plane[p][pos];
        *buf++=m.latch[m.gc[4]&3u];
        ++pos; ++m.aperture_reads;
    }
    return 1;
}
static int context_write(void *cookie,unsigned off,const rg_u8 *buf,unsigned n)
{
    rg_offset pos=plane_address(off,1);
    unsigned p,mode=m.gc[5]&3u;
    assert(cookie==&m && n && (rg_offset)off+n<=BANK_SIZE && mode<=1u);
    while(n--) {
        for(p=0;p<4u;++p) if(m.seq[2]&(1u<<p))
            m.plane[p][pos]=mode?m.latch[p]:*buf;
        ++pos; ++buf; ++m.aperture_writes;
    }
    return 1;
}
static const PAL_VgaPlaneIo context_io={{&m,mock_in,mock_out},context_read,context_write};
static int client_read(void *cookie,rg_offset off,rg_u8 *buf,unsigned n)
{
    Client *c=cookie;
    assert(n && off+n<=c->store.capacity);
    if(c->fail_read) return 0;
    memcpy(buf,c->bytes+off,n); return 1;
}
static int client_write(void *cookie,rg_offset off,const rg_u8 *buf,unsigned n)
{
    Client *c=cookie;
    assert(n && off+n<=c->store.capacity);
    if(c->fail_write) return 0;
    memcpy(c->bytes+off,buf,n); return 1;
}
static void revoked(void)
{
    assert(owner.phase==RG_VIDEO_SWITCHING);
    assert(!rg_video_can_physical(&clients[0].slot));
    assert(!rg_video_can_physical(&clients[1].slot));
}
static int quiet(void *cookie,void *storage)
{
    assert(cookie==&m && storage); revoked(); return 1;
}
static int capture_client(void *cookie,void *storage)
{
    Client *c=storage;
    assert(cookie==&m); revoked();
    return pal_vga_context_capture(binding,&c->image,&live_access,&live_scratch,
                                   transfer_buf,sizeof(transfer_buf));
}
static int restore_client(void *cookie,const void *storage)
{
    const Client *c=storage;
    assert(cookie==&m); revoked();
    if(!pal_vga_context_restore(binding,&c->image,&verification,&live_scratch,
                                transfer_buf,sizeof(transfer_buf))) return 0;
    live_access=c->image.access;
    return 1;
}
static const RG_VideoOps context_ops={quiet,capture_client,restore_client,0};

static void prepare_client(unsigned which,unsigned pages,int et,unsigned buffered)
{
    Client *c=&clients[which];
    PAL_VgaRegisterState r;
    rg_offset size=pages*BANK_SIZE,k,addr=size-17u-which;
    rg_u8 bytes[4],latches[4];
    unsigned p;
    seed(1);
    m.buffered_dac=buffered;
    m.context_pages=pages; m.context_et=et!=0;
    m.crtc[0x36]=0x43; m.crtc[0x37]=0x0f;
    m.bank=et && pages>1u?(which?(pages==2u?0x01u:0x23u):(pages==2u?0x10u:0x32u)):0;
    m.seq[4]=which?14u:2u; m.gc[5]=which?0x40u:0x10u;
    m.gc[6]=which?5u:14u;
    m.seq[1]|=32u;
    assert(pal_vga_register_capture(&io,&r));
    assert(pal_vga_access_seed(&live_access,&r));
    (void)guest_in(&live_access,0x3da);
    guest_out(&live_access,0x3c0,0x13);
    guest_out(&live_access,which?0x3c7:0x3c8,255);
    if(which) { (void)guest_in(&live_access,0x3c9); (void)guest_in(&live_access,0x3c9); }
    else guest_out(&live_access,0x3c9,11);
    if(!which) m.seq[1]&=0xdfu;
    for(p=0;p<4u;++p) {
        for(k=0;k<size;++k)
            m.plane[p][k]=(rg_u8)(k*(p+3u)+(k>>8)+p*17u+which*41u);
        bytes[p]=m.plane[p][addr];
        latches[p]=m.latch[p]=(rg_u8)(0x91u+p*17u+which);
    }
    pal_vga_scratch_reset(&live_scratch,addr);
    pal_vga_scratch_observe(&live_scratch,addr,15u,15u,bytes);
    c->store.cookie=c; c->store.capacity=pages*PAL_VGA_MEMORY_BYTES;
    c->store.read=client_read; c->store.write=client_write;
    c->image.store=&c->store; c->image.extra=et?&c->extra:0;
    assert(pal_vga_context_capture(binding,&c->image,&live_access,&live_scratch,
                                   transfer_buf,sizeof(transfer_buf)));
    assert(c->image.valid && !memcmp(c->image.latches.bytes,latches,4u));
    assert(m.seq[1]&32u);
    for(p=0;p<4u;++p) assert(!memcmp(c->bytes+p*size,m.plane[p],size));
}
static void check_client(unsigned which,unsigned pages)
{
    Client *c=&clients[which];
    unsigned p;
    rg_offset size=pages*BANK_SIZE;
    assert(rg_video_can_physical(&c->slot));
    assert(!rg_video_can_physical(&clients[1u-which].slot));
    assert(m.seq[1]==c->image.regs.seq[1]);
    assert(m.misc==c->image.regs.misc && m.feature==c->image.regs.feature);
    assert(m.seq[0]==c->image.regs.seq[0] && !memcmp(m.seq+2,c->image.regs.seq+2,3u));
    assert(!memcmp(m.gc,c->image.regs.gc,sizeof(m.gc)));
    assert(!memcmp(m.crtc,c->image.regs.crtc,sizeof(c->image.regs.crtc)));
    assert(!memcmp(m.attr,c->image.regs.attr,sizeof(c->image.regs.attr)));
    assert(!memcmp(m.dac,c->image.regs.dac,sizeof(m.dac)) && m.mask==c->image.regs.pel_mask);
    assert(m.seq_index==c->image.regs.seq_index && m.gc_index==c->image.regs.gc_index);
    assert(m.attr_index==c->image.access.attr_index && m.ac_data==c->image.access.attr_data);
    assert(m.dac_read==c->image.access.dac_read &&
           m.dac_pos==c->image.access.dac_index*3u+c->image.access.dac_component);
    assert(!memcmp(m.latch,c->image.latches.bytes,4u));
    assert(live_scratch.known==15u && live_scratch.address==c->image.scratch_address);
    for(p=0;p<4u;++p) {
        assert(!memcmp(c->bytes+p*size,m.plane[p],size));
        assert(live_scratch.bytes[p]==m.plane[p][live_scratch.address]);
    }
    if(m.context_et) assert(m.bank==c->extra.bank && m.key);
}
static void context_setup_policy(unsigned pages,int et,unsigned buffered)
{
    memset(clients,0,sizeof(clients)); memset(&owner,0,sizeof(owner));
    memset(&base,0,sizeof(base));
    if(et) {
        assert(et4k_context_init(&extended,&context_io,pages*PAL_VGA_MEMORY_BYTES,&m,context_key));
        binding=&extended.base;
    } else {
        base.io=&context_io; base.capacity=PAL_VGA_MEMORY_BYTES; binding=&base;
    }
    prepare_client(0,pages,et,buffered); prepare_client(1,pages,et,buffered);
    assert(rg_video_owner_init(&owner,&context_ops,&m)==RG_VIDEO_OK);
    assert(rg_video_attach(&owner,&clients[0].slot,&clients[0])==RG_VIDEO_OK);
    assert(rg_video_attach(&owner,&clients[1].slot,&clients[1])==RG_VIDEO_OK);
    assert(rg_video_set_saved(&clients[0].slot,1)==RG_VIDEO_OK);
    assert(rg_video_set_saved(&clients[1].slot,1)==RG_VIDEO_OK);
}
static void context_setup(unsigned pages,int et)
{
    context_setup_policy(pages,et,0);
}
static void context_roundtrip(unsigned pages,int et)
{
    rg_u8 changed[4]={1,2,3,4};
    unsigned long count;
    rg_offset addr;
    context_setup(pages,et);
    assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_OK);
    check_client(0,pages);
    addr=live_scratch.address;
    m.plane[2][addr]=changed[2]; m.latch[1]=0xaa;
    pal_vga_scratch_observe(&live_scratch,addr,4u,4u,changed);
    /* Unrelated resolved writes don't change scratch knowledge. */
    pal_vga_scratch_observe(&live_scratch,addr-1u,15u,0,0);
    assert(live_scratch.known==15u && live_scratch.bytes[2]==3u);
    m.seq[1]|=32u;
    guest_out(&live_access,0x3c9,12);
    assert(rg_video_switch(&owner,&clients[1].slot)==RG_VIDEO_OK);
    check_client(1,pages);
    assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_OK);
    check_client(0,pages);
    assert(m.plane[2][addr]==3u && m.latch[1]==0xaau);
    assert(live_access.dac_component==2u);
    guest_out(&live_access,0x3c9,13);
    assert(m.dac[765]==11 && m.dac[766]==12 && m.dac[767]==13);
    assert(m.dac_pos==0 && live_access.dac_index==0 && live_access.dac_component==0);
    guest_out(&live_access,0x3c0,5);
    assert(m.attr[0x13]==5 && !m.ac_data);
    pal_vga_scratch_observe(&live_scratch,addr,2u,0,0);
    count=m.io_count;
    assert(rg_video_switch(&owner,&clients[1].slot)==RG_VIDEO_CAPTURE_FAILED);
    assert(m.io_count==count && owner.phase==RG_VIDEO_FAULT);
    assert(!clients[0].image.valid && !clients[0].slot.saved && clients[1].slot.saved);
    assert(!rg_video_can_physical(&clients[0].slot) && !rg_video_can_physical(&clients[1].slot));
}
static void context_failures(void)
{
    unsigned long count,writes;
    PAL_VgaContextIo wrong;
    context_setup(1,0);
    wrong=*binding;
    count=m.io_count;
    assert(!pal_vga_context_restore(&wrong,&clients[0].image,&verification,&live_scratch,
                                    transfer_buf,sizeof(transfer_buf)));
    assert(m.io_count==count && !live_scratch.known);
    clients[0].fail_read=1;
    assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_RESTORE_FAILED);
    assert(m.io_count==count && owner.phase==RG_VIDEO_FAULT && clients[0].slot.saved);
    context_setup(1,0);
    m.drop_unblank=1;
    assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_RESTORE_FAILED);
    assert(owner.phase==RG_VIDEO_FAULT && !live_scratch.known && (m.seq[1]&32u));
    context_setup(4,1);
    m.crtc[0x37]^=1;
    writes=m.aperture_writes;
    assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_RESTORE_FAILED);
    assert(m.aperture_writes==writes && owner.phase==RG_VIDEO_FAULT && !live_scratch.known);
    context_setup(4,1);
    assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_OK);
    clients[0].fail_write=1;
    assert(rg_video_switch(&owner,&clients[1].slot)==RG_VIDEO_CAPTURE_FAILED);
    assert(owner.phase==RG_VIDEO_FAULT && !clients[0].image.valid && clients[1].slot.saved);
    puts("PASS: composite fault boundary (wrong binding, backing read/write, final clock, ET extension mismatch)");
}

/* Actual owner manager + composite hardware replay + virtual memory
 * path. The adapter explicitly checks grant and revokes saved flag
 * after a backing fault, rather than letting the hardware layer own
 * platform policy. */
static void virtual_owner(unsigned pages,int et)
{
    PAL_VgaMemAddress src,dst;
    PAL_VgaContextImage *b;
    rg_offset size=pages*BANK_SIZE;
    rg_u8 expected[4],value,original_mode,original_mask;
    unsigned p;
    unsigned long ports,reads,writes;
    context_setup(pages,et);
    assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_OK);
    assert(rg_video_can_virtual(&clients[1].slot));
    assert(!rg_video_can_virtual(&clients[0].slot));
    b=&clients[1].image;
    src.address=13u; src.read_plane=2; src.write_planes=15;
    dst=src; dst.address=b->scratch_address;
    for(p=0;p<4u;++p) expected[p]=clients[1].bytes[p*size+src.address];
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    assert(pal_vga_virtual_read(b,&src,&value) && value==expected[2]);
    original_mode=b->regs.gc[5]; original_mask=b->regs.seq[2];
    /* The future port trap will supply these temporary guest edits.
     * Actual chain/odd-even address translation is not inferred here:
     * the test passes explicit canonical addresses. */
    b->regs.gc[5]=(rg_u8)((original_mode&~3u)|1u); b->regs.seq[2]=15;
    assert(pal_vga_virtual_write(b,&dst,0));
    b->regs.gc[5]=original_mode; b->regs.seq[2]=original_mask;
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    assert(rg_video_switch(&owner,&clients[1].slot)==RG_VIDEO_OK);
    check_client(1,pages);
    assert(!memcmp(m.latch,expected,4u));
    for(p=0;p<4u;++p) assert(m.plane[p][dst.address]==expected[p]);
    assert(!memcmp(live_scratch.bytes,expected,4u));
    /* A private backing failure must not revoke the current physical
     * owner or permit the invalid private snapshot to be restored. */
    assert(rg_video_can_virtual(&clients[0].slot));
    clients[0].fail_read=1;
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    assert(!pal_vga_virtual_read(&clients[0].image,&src,&value));
    assert(!clients[0].image.valid);
    assert(rg_video_set_saved(&clients[0].slot,0)==RG_VIDEO_OK);
    assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_NO_SNAPSHOT);
    assert(rg_video_can_physical(&clients[1].slot) && !rg_video_can_virtual(&clients[0].slot));
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
}

static unsigned status_calls;
static int private_status(void *cookie,const PAL_VgaRegisterState *regs,unsigned port,rg_u8 *out)
{
    unsigned *count=cookie;
    assert(regs && regs->valid);
    assert(port==0x3dau || port==0x3bau);
    ++*count; *out=9u;
    return 1;
}
static void port_refuse(PAL_VgaRegisterState *r,PAL_VgaAccessState *s,
                         const PAL_VgaPortModel *model,unsigned port,int writing,rg_u8 value)
{
    PAL_VgaRegisterState before=*r;
    PAL_VgaAccessState phase=*s;
    rg_u8 result=0xacu;
    assert(!(writing?pal_vga_port_write(r,s,model,port,value):
                     pal_vga_port_read(r,s,model,port,&result)));
    assert(result==0xacu && !memcmp(&before,r,sizeof(*r)) && !memcmp(&phase,s,sizeof(*s)));
}
static void port_model(void)
{
    PAL_VgaRegisterState r;
    PAL_VgaAccessState s;
    PAL_VgaPortModel model;
    rg_u8 v;
    unsigned policy;
    memset(&r,0,sizeof(r)); r.valid=1; r.misc=0x63; r.seq[0]=3;
    r.seq[4]=3; r.gc[8]=255; r.pel_mask=255;
    assert(pal_vga_access_seed(&s,&r));
    model.dac_commit=PAL_VGA_DAC_UNKNOWN; model.status=private_status; model.cookie=&status_calls;
    status_calls=0;
    assert(pal_vga_port_write(&r,&s,&model,0x3c4u,4));
    assert(pal_vga_port_write(&r,&s,&model,0x3c5u,6));
    assert(pal_vga_port_read(&r,&s,&model,0x3c5u,&v) && v==7u); /* preserve reserved bit */
    assert(pal_vga_port_write(&r,&s,&model,0x3ceu,4));
    assert(pal_vga_port_write(&r,&s,&model,0x3cfu,0xffu));
    assert(pal_vga_port_read(&r,&s,&model,0x3cfu,&v) && v==3u);
    port_refuse(&r,&s,&model,0x3ceu,1,9);
    port_refuse(&r,&s,&model,0x3c4u,1,6);
    assert(pal_vga_port_write(&r,&s,&model,0x3c4u,0));
    port_refuse(&r,&s,&model,0x3c5u,1,1);
    assert(pal_vga_port_write(&r,&s,&model,0x3c4u,1));
    assert(pal_vga_port_write(&r,&s,&model,0x3c5u,32));
    port_refuse(&r,&s,&model,0x3c5u,1,33);
    assert(!pal_vga_port_write_indexed(&r,&s,&model,0x3c4u,0x0100UL));
    assert(r.seq_index==1 && r.seq[0]==3);
    assert(!pal_vga_port_write_indexed(&r,&s,&model,0x3c0u,0x0513UL));
    assert(pal_vga_port_write_indexed(&r,&s,&model,0x3c4u,0x0502UL));
    assert(r.seq_index==2 && r.seq[2]==5);
    assert(pal_vga_port_write(&r,&s,&model,0x3d4u,14));
    assert(pal_vga_port_write(&r,&s,&model,0x3d5u,0x55));
    assert(r.crtc[14]==0x55);
    assert(pal_vga_port_write(&r,&s,&model,0x3d4u,0));
    port_refuse(&r,&s,&model,0x3d5u,1,22);
    assert(pal_vga_port_write(&r,&s,&model,0x3c2u,0x62));
    port_refuse(&r,&s,&model,0x3d4u,0,0);
    assert(pal_vga_port_read(&r,&s,&model,0x3b4u,&v) && v==0u);
    port_refuse(&r,&s,&model,0x3c2u,1,0x66);
    assert(pal_vga_port_write(&r,&s,&model,0x3c0u,0x13));
    assert(s.attr_data && r.attr_index==0x13);
    port_refuse(&r,&s,&model,0x3dau,0,0);
    assert(pal_vga_port_write(&r,&s,&model,0x3c0u,0x0f));
    assert(!s.attr_data && r.attr[19]==15);
    assert(pal_vga_port_write(&r,&s,&model,0x3c0u,0x22));
    port_refuse(&r,&s,&model,0x3c0u,1,0x3f); /* PAS blocks palette */
    assert(pal_vga_port_read(&r,&s,&model,0x3bau,&v) && v==9 && !s.attr_data);
    assert(status_calls==1);
    assert(pal_vga_port_write(&r,&s,&model,0x3c0u,2));
    assert(pal_vga_port_write(&r,&s,&model,0x3c0u,0xff));
    assert(r.attr[2]==63);
    model.status=0;
    assert(pal_vga_port_write(&r,&s,&model,0x3c0u,0x13));
    port_refuse(&r,&s,&model,0x3bau,0,0);
    assert(pal_vga_port_write(&r,&s,&model,0x3c0u,0));
    port_refuse(&r,&s,&model,0x3c9u,1,5);
    port_refuse(&r,&s,&model,0x3c6u,1,0);
    port_refuse(&r,&s,&model,0x3cdu,1,0x32);
    for(policy=1;policy<=2u;++policy) {
        model.dac_commit=(PAL_VgaDacCommit)policy;
        r.dac[255][0]=1; r.dac[255][1]=2; r.dac[255][2]=3;
        assert(pal_vga_port_write(&r,&s,&model,0x3c8u,255));
        assert(pal_vga_port_write(&r,&s,&model,0x3c9u,0xf1));
        assert(r.dac[255][0]==(policy==1?49:1) && s.pending[0]==49);
        port_refuse(&r,&s,&model,0x3c8u,0,0);
        port_refuse(&r,&s,&model,0x3c9u,0,0);
        /* Readdress before completing: buffered prefix discarded. */
        assert(pal_vga_port_write(&r,&s,&model,0x3c7u,255));
        assert(pal_vga_port_read(&r,&s,&model,0x3c9u,&v) && v==(policy==1?49:1));
        port_refuse(&r,&s,&model,0x3c9u,1,0);
        assert(pal_vga_port_write(&r,&s,&model,0x3c8u,255));
        assert(pal_vga_port_write(&r,&s,&model,0x3c9u,10));
        assert(pal_vga_port_write(&r,&s,&model,0x3c9u,20));
        assert(pal_vga_port_write(&r,&s,&model,0x3c9u,30));
        assert(s.dac_index==0 && s.dac_component==0);
        assert(r.dac[255][0]==10 && r.dac[255][1]==20 && r.dac[255][2]==30);
        assert(pal_vga_port_read(&r,&s,&model,0x3c8u,&v) && v==0);
        assert(pal_vga_port_write(&r,&s,&model,0x3c7u,255));
        assert(pal_vga_port_read(&r,&s,&model,0x3c7u,&v) && v==3);
        assert(pal_vga_port_read(&r,&s,&model,0x3c9u,&v) && v==10);
        assert(pal_vga_port_read(&r,&s,&model,0x3c9u,&v) && v==20);
        assert(pal_vga_port_read(&r,&s,&model,0x3c9u,&v) && v==30);
        assert(s.dac_index==0 && !s.dac_component);
    }
    puts("PASS: private indexed VGA ports, conservative writes, AC phase, both DAC commit models and atomic refusals");
}

/* Independent expected mode intervals, not derived from the
 * implementation. Exercise both high vertical bits, wrapped low
 * retrace comparator, all character-clock positions and long jumps. */
static void timing_profile(void)
{
    PAL_VgaRegisterState r,other;
    PAL_VgaTimingProfile p,bad;
    PAL_VgaTiming a,b;
    rg_offset k,frame,old;
    unsigned mode,x,y;
    rg_u8 got,want;
    static const unsigned vt[3]={449u,525u,806u};
    static const unsigned va[3]={400u,480u,768u};
    static const unsigned rs[3]={412u,490u,771u};
    static const unsigned re[3]={414u,492u,773u};
    memset(&r,0,sizeof(r)); r.valid=1; r.misc=1; r.seq[0]=3;
    r.crtc[0]=0x5f; r.crtc[1]=0x4f; r.crtc[0x17]=0x80;
    for(mode=0;mode<3u;++mode) {
        /* VGA-like 400/480-line timing and a high-bit exercise. */
        r.crtc[6]=(rg_u8)(vt[mode]-2u);
        r.crtc[0x12]=(rg_u8)(va[mode]-1u);
        r.crtc[0x10]=(rg_u8)rs[mode];
        r.crtc[0x11]=(rg_u8)(re[mode]&15u);
        r.crtc[7]=(rg_u8)(mode==0?0x07u:mode==1?0x26u:0xe5u);
        assert(pal_vga_timing_vga_profile(&r,&p));
        assert(p.h_total==100u && p.h_active==80u &&
               p.v_total==vt[mode] && p.v_active==va[mode] &&
               p.v_retrace_start==rs[mode] && p.v_retrace_end==re[mode]);
        assert(pal_vga_timing_init(&a,&r,&p,0,PAL_VGA_STATUS7_ZERO));
        other=r; other.misc=0;
        assert(pal_vga_timing_init(&b,&other,&p,100UL*rs[mode],PAL_VGA_STATUS7_INVERSE_VR));
        frame=100UL*vt[mode];
        for(k=0;k<frame;++k) {
            x=(unsigned)(k%100UL); y=(unsigned)(k/100UL);
            want=(rg_u8)((x>=80u || y>=va[mode]?1u:0u) |
                         (y>=rs[mode] && y<re[mode]?8u:0u));
            assert(pal_vga_timing_status(&a,&r,0x3dau,&got) && got==want);
            assert(pal_vga_timing_status(&a,&r,0x3dau,&got) && got==want && a.phase==k);
            assert(pal_vga_timing_advance(&a,1));
        }
        assert(!a.phase && b.phase==100UL*rs[mode]);
        assert(pal_vga_timing_status(&b,&other,0x3bau,&got) && got==9u);
        assert(pal_vga_timing_advance(&a,~0UL));
        assert(a.phase==~0UL%frame);
        old=a.phase;
        assert(pal_vga_timing_advance(&a,frame*19UL+17UL));
        assert(a.phase==(old+17UL)%frame);
        got=0xab;
        assert(!pal_vga_timing_status(&a,&other,0x3bau,&got) && got==0xab);
        assert(!pal_vga_timing_status(&a,&r,0x3bau,&got) && got==0xab);
        r.misc=0;
        assert(pal_vga_timing_status(&a,&r,0x3bau,&got));
        r.misc=1;
    }
    /* Retrace end comparator wraps low four bits but not full frame. */
    r.crtc[0x10]=0x0e; r.crtc[0x11]=1;
    assert(pal_vga_timing_vga_profile(&r,&p) && p.v_retrace_start==782u && p.v_retrace_end==785u);
    bad=p;
    r.crtc[0x11]=14;
    assert(!pal_vga_timing_vga_profile(&r,&p) && !memcmp(&p,&bad,sizeof(p)));
    r.crtc[0x11]=1; r.crtc[0x17]|=4u;
    assert(!pal_vga_timing_vga_profile(&r,&p)); r.crtc[0x17]&=0xfbu;
    r.crtc[9]|=128u; assert(!pal_vga_timing_vga_profile(&r,&p)); r.crtc[9]=0;
    r.crtc[3]|=32u; assert(!pal_vga_timing_vga_profile(&r,&p)); r.crtc[3]=0;
    bad=p; bad.h_active=bad.h_total;
    assert(!pal_vga_timing_init(&a,&r,&bad,0,PAL_VGA_STATUS7_ZERO) && !a.valid);
    bad=p; bad.v_retrace_end=bad.v_total+1u;
    assert(!pal_vga_timing_init(&a,&r,&bad,0,PAL_VGA_STATUS7_ZERO));
    assert(!pal_vga_timing_init(&a,&r,&p,(rg_offset)p.h_total*p.v_total,PAL_VGA_STATUS7_ZERO));
    assert(pal_vga_timing_init(&a,&r,&p,0,PAL_VGA_STATUS7_ZERO));
    pal_vga_timing_forget(&a);
    got=0xee;
    assert(!pal_vga_timing_advance(&a,1) &&
           !pal_vga_timing_status(&a,&r,0x3dau,&got) && got==0xee);
    /* Maximum admitted profile keeps phase + remainder well within
     * 32-bit unsigned long, even when a native elapsed tick wraps. */
    bad.h_total=8192u; bad.h_active=8191u;
    bad.v_total=8192u; bad.v_active=8190u;
    bad.v_retrace_start=8190u; bad.v_retrace_end=8192u;
    frame=8192UL*8192UL;
    assert(pal_vga_timing_init(&a,&r,&bad,frame-1UL,PAL_VGA_STATUS7_ZERO));
    assert(pal_vga_timing_status(&a,&r,0x3dau,&got) && got==9);
    assert(pal_vga_timing_advance(&a,~0UL) && a.phase==frame-2UL);
    assert(pal_vga_timing_advance(&a,2) && !a.phase);
    bad.h_total=8193u;
    assert(!pal_vga_timing_init(&a,&r,&bad,0,PAL_VGA_STATUS7_ZERO));
    puts("PASS: normalized VGA raster timing, all frame positions, overflow fields, modular clock and independent VM phase");
}

static void guest_reg_write(PAL_VgaGuestMemory *g,const PAL_VgaPortModel *model,
                             unsigned port,unsigned index,rg_u8 value)
{
    assert(pal_vga_guest_port_write_indexed(g,model,port,
                           ((unsigned long)value<<8)|index)==PAL_VGA_GUEST_OK);
}

static PAL_VgaGuestMap guest_decode(void *cookie,const PAL_VgaContextImage *s,
                                   rg_offset physical,int writing,PAL_VgaCpuRoute *route)
{
    int et=*(int *)cookie;
    rg_offset cap=s->store->capacity;
    if((s->regs.seq[4]&14u)==6u) {
        int ok=et?et4k_memory_sequential(&s->regs,s->extra,cap,physical,writing,&route->byte):
                   pal_vga_memory_sequential(&s->regs,cap,physical,0,&route->byte);
        if(!ok) return PAL_VGA_GUEST_UNMAPPED;
        route->latch_address=route->byte.address;
        return PAL_VGA_GUEST_SEQUENTIAL;
    }
    if(et) {
        if(!et4k_memory_route(&s->regs,s->extra,cap,physical,route)) return PAL_VGA_GUEST_UNMAPPED;
    } else if(!pal_vga_memory_route(&s->regs,cap,physical,(s->regs.seq[4]&8u)?
                 PAL_VGA_LOCATION_CHAIN_ALIGNED:PAL_VGA_LOCATION_ODD_ALIGNED,route))
        return PAL_VGA_GUEST_UNMAPPED;
    return PAL_VGA_GUEST_ROUTED;
}

static int bind_guest(PAL_VgaGuestVm *vm,unsigned p,int et)
{
    return et?et4k_guest_vm_bind(vm,&clients[p].slot,&clients[p].image,&extended):
              pal_vga_guest_vm_bind_ibm(vm,&clients[p].slot,&clients[p].image,&base);
}
static void vm_reg_write(PAL_VgaGuestVm *vm,unsigned port,unsigned index,rg_u8 value)
{
    assert(pal_vga_guest_vm_out(vm,port,2,((unsigned long)value<<8)|index)==PAL_VGA_GUEST_OK);
}

/* Real ownership transaction, but a private CPU read observes a
 * different byte row from the latches it installs on the next grant. */
static void routed_owner(unsigned pages,int et)
{
    PAL_VgaCpuRoute route;
    PAL_VgaGuestVm guest[2];
    PAL_VgaTimingProfile shape={100u,80u,449u,400u,412u,414u};
    rg_u8 old_rgb[3];
    PAL_VgaContextImage *b;
    rg_offset size=pages*BANK_SIZE;
    rg_u8 expected[4],got,byte,seq4,gc5,gc6,gc4;
    unsigned p;
    unsigned long ports,reads,writes,port_value;
    context_setup_policy(pages,et,1);
    for(p=0;p<2u;++p) assert(bind_guest(&guest[p],p,et));
    assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_OK);
    assert(rg_video_can_virtual(&clients[1].slot));
    b=&clients[1].image;
    assert(pal_vga_guest_vm_rebase(&guest[1],&shape,0,1,1)==PAL_VGA_GUEST_OK);
    assert(guest[1].ports.dac_commit==PAL_VGA_DAC_TRIPLET);
    memcpy(old_rgb,b->regs.dac[255],3);
    /* Model a guest bank-zero selection before chained access. */
    if(et) {
        assert(pal_vga_guest_vm_out(&guest[1],0x3cdu,1,0)==PAL_VGA_GUEST_OK);
        assert(et4k_memory_route(&b->regs,&clients[1].extra,size*4UL,0xa1237UL,&route));
    } else assert(pal_vga_memory_route(&b->regs,size*4UL,0xa1237UL,
                     PAL_VGA_LOCATION_CHAIN_ALIGNED,&route));
    assert(route.byte.read_plane==3u);
    for(p=0;p<4u;++p) expected[p]=clients[1].bytes[p*size+route.latch_address];
    byte=clients[1].bytes[3*size+route.byte.address];
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    assert(pal_vga_guest_vm_read(&guest[0],0xb8000UL,&got)==PAL_VGA_GUEST_DENIED);
    assert(pal_vga_guest_vm_out(&guest[0],0x3c4u,1,2)==PAL_VGA_GUEST_DENIED);
    assert(pal_vga_guest_vm_out(&guest[1],0x3cdu,1,0)==
           (et?PAL_VGA_GUEST_OK:PAL_VGA_GUEST_UNSUPPORTED));
    assert(pal_vga_guest_vm_read(&guest[1],0xb0000UL,&got)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(clients[1].slot.saved);
    /* Same service handles sequential mode without a second API or
     * extra backing read. Restore the captured mode before grant. */
    seq4=b->regs.seq[4]; gc5=b->regs.gc[5]; gc6=b->regs.gc[6]; gc4=b->regs.gc[4];
    vm_reg_write(&guest[1],0x3c4u,4,6);
    vm_reg_write(&guest[1],0x3ceu,5,0);
    vm_reg_write(&guest[1],0x3ceu,6,5);
    vm_reg_write(&guest[1],0x3ceu,4,2);
    assert(pal_vga_guest_vm_read(&guest[1],0xa2345UL,&got)==PAL_VGA_GUEST_OK);
    assert(got==clients[1].bytes[2*size+0x2345UL]);
    vm_reg_write(&guest[1],0x3c4u,4,seq4);
    vm_reg_write(&guest[1],0x3ceu,5,gc5);
    vm_reg_write(&guest[1],0x3ceu,6,gc6);
    vm_reg_write(&guest[1],0x3ceu,4,gc4);
    assert(pal_vga_guest_vm_read(&guest[1],0xa1237UL,&got)==PAL_VGA_GUEST_OK && got==byte);
    assert(!memcmp(b->latches.bytes,expected,4u));
    /* This is the restricted ordinary replace write model, not a
     * claim of general chained write-mode qualification. */
    vm_reg_write(&guest[1],0x3ceu,1,0);
    vm_reg_write(&guest[1],0x3ceu,3,0);
    vm_reg_write(&guest[1],0x3ceu,8,255);
    vm_reg_write(&guest[1],0x3c4u,2,15);
    assert(pal_vga_guest_vm_out(&guest[1],0x3c8u,1,255)==PAL_VGA_GUEST_OK);
    assert(pal_vga_guest_vm_out(&guest[1],0x3c9u,1,17)==PAL_VGA_GUEST_OK);
    assert(pal_vga_guest_vm_out(&guest[1],0x3c9u,1,18)==PAL_VGA_GUEST_OK);
    assert(!memcmp(b->regs.dac[255],old_rgb,3));
    assert(pal_vga_guest_vm_in(&guest[1],0x3dau,1,&port_value)==PAL_VGA_GUEST_OK);
    assert(pal_vga_guest_vm_out(&guest[1],0x3c0u,1,0x13)==PAL_VGA_GUEST_OK);
    assert(pal_vga_guest_vm_write(&guest[1],0xa1237UL,0xd3u)==PAL_VGA_GUEST_OK);
    assert(!memcmp(b->latches.bytes,expected,4u));
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    assert(rg_video_switch(&owner,&clients[1].slot)==RG_VIDEO_OK);
    check_client(1,pages);
    assert(!memcmp(m.latch,expected,4u));
    assert(m.plane[3][route.byte.address]==0xd3u);
    assert(!memcmp(m.dac+765,old_rgb,3) && live_access.dac_component==2u);
    assert(live_access.attr_data && live_access.attr_index==0x13u);
    guest_out(&live_access,0x3c9u,19);
    guest_out(&live_access,0x3c0u,5);
    assert(m.dac[765]==17 && m.dac[766]==18 && m.dac[767]==19 && m.attr[0x13]==5);
    assert(pal_vga_guest_vm_write(&guest[1],0xa1237UL,0)==PAL_VGA_GUEST_DENIED);
    /* Now A is saved. An injected private backing fault must revoke A
     * without changing the live B owner or touching physical ports. */
    if(et) assert(pal_vga_guest_vm_out(&guest[0],0x3cdu,1,0)==PAL_VGA_GUEST_OK);
    clients[0].fail_read=1;
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    assert(pal_vga_guest_vm_read(&guest[0],0xb8001UL,&got)==PAL_VGA_GUEST_IMAGE_FAULT);
    assert(!clients[0].slot.saved && !clients[0].image.valid);
    assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_NO_SNAPSHOT);
    assert(rg_video_can_physical(&clients[1].slot));
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
}
/* Exercise every supported capacity, actual independent read/write
 * pages, byte readback, unsupported KEY/extension event atomicity,
 * adapter identity and owner switch without a physical port access. */
static void et_guest_banks(unsigned pages)
{
    PAL_VgaGuestMemory g[2];
    PAL_VgaPortModel model={PAL_VGA_DAC_COMPONENT,private_status,&status_calls};
    ET4K_ExtRegisters before;
    PAL_VgaRegisterState regs;
    PAL_VgaAccessState access;
    ET4K_ContextIo wrong;
    rg_u8 bank,got,expected;
    unsigned i,p,read_page=pages-1u,write_page=0;
    unsigned long ports,reads,writes;
    rg_offset size=pages*BANK_SIZE,off=0x1234UL;
    int et=1;
    context_setup(pages,1);
    for(i=0;i<2u;++i)
        assert(pal_vga_guest_memory_bind(&g[i],&clients[i].slot,&clients[i].image,guest_decode,&et));
    assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_OK);
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    wrong=extended;
    assert(et4k_guest_port_write(&g[1],&wrong,&model,0x3cdu,0)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(et4k_guest_port_write(&g[0],&extended,&model,0x3cdu,0)==PAL_VGA_GUEST_DENIED);
    before=clients[1].extra;
    regs=clients[1].image.regs; access=clients[1].image.access;
    got=0x5a;
    assert(et4k_guest_port_read(&g[1],&extended,&model,0x3bfu,&got)==PAL_VGA_GUEST_UNSUPPORTED && got==0x5a);
    assert(et4k_guest_port_write(&g[1],&extended,&model,0x3bfu,3)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(et4k_guest_port_write(&g[1],&extended,&model,0x3d8u,0xa0)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(et4k_guest_port_write(&g[1],&extended,&model,0x3b8u,0)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(et4k_guest_port_write(&g[1],&extended,&model,0x3cdu,(rg_u8)(pages<<4))==PAL_VGA_GUEST_UNSUPPORTED);
    assert(et4k_guest_port_write(&g[1],&extended,&model,0x3cdu,(rg_u8)pages)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(et4k_guest_port_write_indexed(&g[1],&extended,&model,0x3cdu,0x1234UL)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(et4k_guest_port_write_indexed(&g[1],&extended,&model,0x3d4u,0x0036UL)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(!memcmp(&before,&clients[1].extra,sizeof(before)));
    assert(!memcmp(&regs,&clients[1].image.regs,sizeof(regs)));
    assert(!memcmp(&access,&clients[1].image.access,sizeof(access)));
    assert(clients[1].slot.saved);
    /* All 256 selector bytes; reject any outside the plane-page
     * bound without aliasing, clamping, or changing readback. */
    for(i=0;i<256u;++i) {
        rg_u8 old=clients[1].extra.bank;
        int valid=(i>>4)<pages && (i&15u)<pages;
        assert(et4k_guest_port_write(&g[1],&extended,&model,0x3cdu,(rg_u8)i)==
               (valid?PAL_VGA_GUEST_OK:PAL_VGA_GUEST_UNSUPPORTED));
        assert(et4k_guest_port_read(&g[1],&extended,&model,0x3cdu,&got)==PAL_VGA_GUEST_OK);
        assert(got==(valid?(rg_u8)i:old));
    }
    bank=(rg_u8)(read_page<<4|write_page);
    assert(et4k_guest_port_write(&g[1],&extended,&model,0x3cdu,bank)==PAL_VGA_GUEST_OK);
    assert(et4k_guest_port_read(&g[1],&extended,&model,0x3cdu,&got)==PAL_VGA_GUEST_OK && got==bank);
    assert(et4k_guest_port_read(&g[1],&extended,&model,0x3cdu,0)==PAL_VGA_GUEST_UNSUPPORTED);
    if(bank) assert(pal_vga_guest_memory_read(&g[1],0xa1234UL,&got)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(et4k_guest_port_write_indexed(&g[1],&extended,&model,0x3c4u,0x0604UL)==PAL_VGA_GUEST_OK);
    guest_reg_write(&g[1],&model,0x3ceu,5,0);
    guest_reg_write(&g[1],&model,0x3ceu,6,5);
    guest_reg_write(&g[1],&model,0x3ceu,4,2);
    guest_reg_write(&g[1],&model,0x3ceu,1,0);
    guest_reg_write(&g[1],&model,0x3ceu,3,0);
    guest_reg_write(&g[1],&model,0x3ceu,8,255);
    guest_reg_write(&g[1],&model,0x3c4u,2,15);
    expected=clients[1].bytes[2*size+read_page*BANK_SIZE+off];
    assert(pal_vga_guest_memory_read(&g[1],0xa0000UL+off,&got)==PAL_VGA_GUEST_OK && got==expected);
    assert(pal_vga_guest_memory_write(&g[1],0xa0000UL+off,0xe7)==PAL_VGA_GUEST_OK);
    for(p=0;p<4u;++p)
        assert(clients[1].bytes[p*size+write_page*BANK_SIZE+off]==0xe7);
    if(pages>1u) assert(clients[1].bytes[2*size+read_page*BANK_SIZE+off]==expected);
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    assert(rg_video_switch(&owner,&clients[1].slot)==RG_VIDEO_OK);
    check_client(1,pages);
    assert(m.bank==bank);
    for(p=0;p<4u;++p) assert(m.plane[p][off]==0xe7);
    /* Invalid extension image revokes only the saved slot. */
    clients[0].extra.valid=0;
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    assert(et4k_guest_port_read(&g[0],&extended,&model,0x3cdu,&got)==PAL_VGA_GUEST_IMAGE_FAULT);
    assert(!clients[0].slot.saved && !clients[0].image.valid);
    assert(rg_video_can_physical(&clients[1].slot));
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
}

static void timing_owner(unsigned pages,int et)
{
    PAL_VgaTiming timing[2];
    PAL_VgaTimingProfile profile={100u,80u,449u,400u,412u,414u};
    PAL_VgaPortModel model[2];
    const PAL_VgaGuestProfile *qualified;
    PAL_VgaGuestMemory guest[2];
    PAL_VgaAccessState old;
    PAL_VgaContextImage *image;
    unsigned i;
    rg_u8 got;
    unsigned long ports,reads,writes;
    qualified=pal_vga_guest_profile(et?PAL_VGA_QUALIFIED_86BOX_ET4K_1024:
                               PAL_VGA_QUALIFIED_86BOX_IBM_256,pages*PAL_VGA_MEMORY_BYTES);
    assert(qualified);
    context_setup_policy(pages,et,1);
    for(i=0;i<2u;++i) {
        assert(pal_vga_guest_memory_bind(&guest[i],&clients[i].slot,&clients[i].image,guest_decode,&et));
        assert(pal_vga_guest_profile_ports(qualified,&timing[i],&model[i],
                     &clients[i].image.regs,&profile,i?0:41200UL));
    }
    assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_OK);
    image=&clients[1].image;
    assert(image->access.attr_data); /* captured AC data phase */
    old=image->access; got=0x55;
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    assert(pal_vga_guest_port_read(&guest[0],&model[0],0x3dau,&got)==PAL_VGA_GUEST_DENIED);
    assert(pal_vga_guest_port_read(&guest[1],&model[0],0x3dau,&got)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(pal_vga_guest_port_read(&guest[1],&model[1],0x3bau,&got)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(got==0x55 && !memcmp(&old,&image->access,sizeof(old)));
    assert(pal_vga_guest_port_read(&guest[1],&model[1],0x3dau,&got)==PAL_VGA_GUEST_OK && got==(et?128:0));
    assert(!image->access.attr_data);
    assert(pal_vga_timing_advance(&timing[1],80));
    assert(pal_vga_guest_port_read(&guest[1],&model[1],0x3dau,&got)==PAL_VGA_GUEST_OK && got==(et?129:1));
    assert(pal_vga_timing_advance(&timing[1],41120UL));
    if(et) assert(et4k_guest_port_read(&guest[1],&extended,&model[1],0x3dau,&got)==PAL_VGA_GUEST_OK && got==9);
    else assert(pal_vga_guest_port_read(&guest[1],&model[1],0x3dau,&got)==PAL_VGA_GUEST_OK && got==9);
    assert(pal_vga_guest_port_write(&guest[1],&model[1],0x3c0u,0x13)==PAL_VGA_GUEST_OK);
    assert(image->access.attr_data);
    pal_vga_timing_forget(&timing[1]); got=0x55;
    assert(pal_vga_guest_port_read(&guest[1],&model[1],0x3dau,&got)==PAL_VGA_GUEST_UNSUPPORTED &&
           got==0x55 && image->access.attr_data && clients[1].slot.saved);
    assert(pal_vga_guest_profile_ports(qualified,&timing[1],&model[1],&image->regs,&profile,41400UL));
    assert(pal_vga_guest_port_read(&guest[1],&model[1],0x3dau,&got)==PAL_VGA_GUEST_OK && got==(et?129:1));
    assert(!image->access.attr_data);
    assert(timing[0].phase==41200UL && timing[1].phase==41400UL);
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    assert(rg_video_switch(&owner,&clients[1].slot)==RG_VIDEO_OK);
    check_client(1,pages);
    assert(!live_access.attr_data);
    assert(pal_vga_guest_port_read(&guest[1],&model[1],0x3dau,&got)==PAL_VGA_GUEST_DENIED);
    /* Timing is logical VM scheduling state, not restored on the
     * physical raster. Policy explicitly rebases when required. */
    assert(timing[1].phase==41400UL);
}
static void qualified_profiles(void)
{
    const PAL_VgaGuestProfile *ibm,*et;
    PAL_VgaGuestProfile bad;
    PAL_VgaRegisterState r;
    PAL_VgaTiming a,b;
    PAL_VgaTimingProfile p={100u,80u,525u,480u,490u,492u};
    PAL_VgaPortModel ma,mb;
    PAL_VgaCpuRoute route;
    rg_offset k;
    rg_u8 x,y;
    ibm=pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_IBM_256,262144UL);
    et=pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_ET4K_1024,1048576UL);
    assert(ibm && et && ibm->dac_commit==PAL_VGA_DAC_TRIPLET && et->dac_commit==PAL_VGA_DAC_TRIPLET);
    assert(!pal_vga_guest_profile(PAL_VGA_QUALIFIED_NONE,262144UL));
    assert(!pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_ET4K_1024,524288UL));
    assert(!pal_vga_guest_profile(PAL_VGA_QUALIFIED_86BOX_IBM_256,1048576UL));
    memset(&r,0,sizeof(r)); r.valid=1; r.misc=3; r.seq[0]=3;
    assert(pal_vga_guest_profile_ports(ibm,&a,&ma,&r,&p,0));
    assert(pal_vga_guest_profile_ports(et,&b,&mb,&r,&p,0));
    for(k=0;k<52500UL;++k) {
        /* Screen-off should not change the normalized timing policy. */
        r.seq[1]=(rg_u8)(k&1u?32u:0u);
        assert(ma.status(ma.cookie,&r,0x3dau,&x));
        assert(mb.status(mb.cookie,&r,0x3dau,&y));
        assert(y==(rg_u8)(x|((x&8u)?0u:128u)));
        assert(pal_vga_timing_advance(&a,1) && pal_vga_timing_advance(&b,1));
    }
    bad=*et; bad.status7=(PAL_VgaStatusBit7)9;
    assert(!pal_vga_guest_profile_ports(&bad,&b,&mb,&r,&p,0) && !b.valid);
    r.seq[4]=14; r.seq[2]=15; r.gc[5]=0x40; r.gc[6]=5; r.gc[8]=255;
    assert(pal_vga_guest_profile_route(ibm,&r,262144UL,0xa1237UL,1,&route));
    assert(route.byte.address==0x1234UL && route.latch_address==0x1237UL);
    assert(pal_vga_guest_profile_route(et,&r,1048576UL,0xa1237UL,1,&route));
    assert(route.byte.address==0x48dUL && route.latch_address==0x48dUL);
    bad=*et; bad.routed_replace=0;
    assert(!pal_vga_guest_profile_route(&bad,&r,1048576UL,0xa1237UL,1,&route));
    assert(pal_vga_guest_profile_route(&bad,&r,1048576UL,0xa1237UL,0,&route));
    r.gc[8]=0x7f;
    assert(!pal_vga_guest_profile_route(et,&r,1048576UL,0xa1237UL,1,&route));
    assert(!pal_vga_guest_profile_route(et,&r,262144UL,0xa1237UL,0,&route));
    r.gc[5]|=8u;
    assert(!pal_vga_guest_profile_route(et,&r,1048576UL,0xa1237UL,0,&route));
    puts("PASS: explicit v0216/v0221 board profiles, triplet DAC, status bit7 polarity and restricted routed writes");
}
static void vm_dispatch(unsigned pages,int et)
{
    PAL_VgaGuestVm a,b,wrong;
    PAL_VgaTimingProfile shape={100u,80u,449u,400u,412u,414u};
    PAL_VgaAccessState access;
    PAL_VgaRegisterState regs;
    unsigned long value,ports,reads,writes,elapsed=~0UL,expected,part;
    rg_u8 byte;
    unsigned i;
    context_setup_policy(pages,et,1);
    assert(bind_guest(&a,0,et) && bind_guest(&b,1,et));
    assert(!(et?pal_vga_guest_vm_bind_ibm(&wrong,&clients[0].slot,&clients[0].image,&extended.base):
                et4k_guest_vm_bind(&wrong,&clients[0].slot,&clients[0].image,&extended)));
    assert(pal_vga_guest_vm_in(&wrong,0x3da,1,&value)==PAL_VGA_GUEST_DENIED);
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    value=0xdeadUL;
    access=clients[1].image.access; regs=clients[1].image.regs;
    assert(pal_vga_guest_vm_in(&b,0x3da,1,&value)==PAL_VGA_GUEST_UNSUPPORTED && value==0xdeadUL);
    assert(pal_vga_guest_vm_advance(&b,1)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(pal_vga_guest_vm_in(&b,0x3da,2,&value)==PAL_VGA_GUEST_UNSUPPORTED && value==0xdeadUL);
    assert(pal_vga_guest_vm_out(&b,0x3c0,2,0x1234)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(pal_vga_guest_vm_out(&b,0x3c4,1,256)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(pal_vga_guest_vm_out(&b,0x3c4,2,65536UL)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(pal_vga_guest_vm_out(&b,0x3c4,4,0)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(pal_vga_guest_vm_out(&b,0x3bf,1,3)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(!memcmp(&access,&clients[1].image.access,sizeof(access)));
    assert(!memcmp(&regs,&clients[1].image.regs,sizeof(regs)));
    assert(pal_vga_guest_vm_rebase(&a,&shape,41200UL,3,2)==PAL_VGA_GUEST_OK);
    assert(pal_vga_guest_vm_rebase(&b,&shape,0,3,2)==PAL_VGA_GUEST_OK);
    for(i=1;i<=1000u;++i) {
        assert(pal_vga_guest_vm_advance(&b,1)==PAL_VGA_GUEST_OK);
        assert(b.timing.phase==(rg_offset)i*3UL/2UL && b.fraction==i%2u);
    }
    assert(pal_vga_guest_vm_in(&a,0x3da,1,&value)==PAL_VGA_GUEST_OK && value==9UL);
    assert(pal_vga_guest_vm_in(&b,0x3da,1,&value)==PAL_VGA_GUEST_OK && value==(et?128UL:0UL));
    assert(a.timing.phase==41200UL && b.timing.phase==1500UL);
    assert(pal_vga_guest_vm_rebase(&b,&shape,0,65535u,65534u)==PAL_VGA_GUEST_OK);
    part=(elapsed%65534UL)*65535UL;
    expected=((elapsed/65534UL%44900UL)*65535UL+part/65534UL)%44900UL;
    assert(pal_vga_guest_vm_advance(&b,elapsed)==PAL_VGA_GUEST_OK);
    assert(b.timing.phase==expected && b.fraction==part%65534UL);
    assert(pal_vga_guest_vm_rebase(&b,&shape,0,1,0)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(pal_vga_guest_vm_advance(&b,0)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(pal_vga_guest_vm_rebase(&b,&shape,0,1,1)==PAL_VGA_GUEST_OK);
    if(et) {
        assert(pal_vga_guest_vm_out(&b,0x3cd,1,0x23)==PAL_VGA_GUEST_OK);
        assert(pal_vga_guest_vm_in(&b,0x3cd,1,&value)==PAL_VGA_GUEST_OK && value==0x23);
        assert(pal_vga_guest_vm_read(&b,0xa1237UL,&byte)==PAL_VGA_GUEST_UNSUPPORTED);
        assert(pal_vga_guest_vm_out(&b,0x3cd,1,0)==PAL_VGA_GUEST_OK);
    }
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    /* A complete physical round trip with no intervening VM calls
     * invalidates the prior timing snapshot via the owner serial. */
    assert(rg_video_switch(&owner,&clients[1].slot)==RG_VIDEO_OK);
    assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_OK);
    value=0xdeadUL;
    assert(pal_vga_guest_vm_in(&b,0x3da,1,&value)==PAL_VGA_GUEST_UNSUPPORTED && value==0xdeadUL);
    assert(pal_vga_guest_vm_advance(&b,1)==PAL_VGA_GUEST_UNSUPPORTED);
    assert(pal_vga_guest_vm_rebase(&b,&shape,0,1,1)==PAL_VGA_GUEST_OK);
    assert(pal_vga_guest_vm_in(&a,0x3da,1,&value)==PAL_VGA_GUEST_DENIED);
    assert(pal_vga_guest_vm_out(&a,0x3c4,1,2)==PAL_VGA_GUEST_DENIED);
    assert(pal_vga_guest_vm_read(&a,0xa0000UL,&byte)==PAL_VGA_GUEST_DENIED);
    assert(rg_video_set_saved(&clients[1].slot,1)==RG_VIDEO_OK);
    assert(pal_vga_guest_vm_advance(&b,1)==PAL_VGA_GUEST_UNSUPPORTED);
    if(et) {
        clients[1].extra.valid=0;
        assert(pal_vga_guest_vm_read(&b,0xa0000UL,&byte)==PAL_VGA_GUEST_IMAGE_FAULT);
        assert(!clients[1].slot.saved && rg_video_can_physical(&clients[0].slot));
    }
    pal_vga_guest_vm_unbind(&b);
    assert(pal_vga_guest_vm_in(&b,0x3da,1,&value)==PAL_VGA_GUEST_DENIED);
    assert(rg_video_detach(&clients[1].slot)==RG_VIDEO_OK);
    pal_vga_guest_vm_unbind(&a);
}
/* Use the registry's real slot association with the same saved image
 * and VGA dispatcher as earlier tests. No native callback or I/O trap
 * is installed; every guest dispatch must first pass the life gate. */
static void lifecycle_dispatch(unsigned pages,int et)
{
    RG_VideoVmRegistry registry;
    RG_VideoVm entry[2];
    RG_VideoVmRef a,b,stale;
    PAL_VgaGuestVm vm[2];
    PAL_VgaTimingProfile shape={100u,80u,449u,400u,412u,414u};
    unsigned i;
    unsigned long value,ports,reads,writes;
    rg_u8 byte;
    context_setup_policy(pages,et,1);
    memset(&registry,0,sizeof(registry)); memset(entry,0,sizeof(entry));
    assert(rg_video_vm_init(&registry,&owner)==RG_VIDEO_OK);
    for(i=0;i<2u;++i) {
        assert(rg_video_detach(&clients[i].slot)==RG_VIDEO_OK);
        assert(rg_video_vm_create(&registry,&entry[i],&clients[i].slot,
                                  &clients[i],100UL+i,i==0)==RG_VIDEO_OK);
        assert(bind_guest(&vm[i],i,et));
        assert(rg_video_vm_publish(&registry,entry[i].ref,1)==RG_VIDEO_OK);
        assert(rg_video_vm_ready(&registry,entry[i].ref)==RG_VIDEO_OK);
    }
    a=entry[0].ref; b=entry[1].ref;
    assert(rg_video_vm_select(&registry,&a)==RG_VIDEO_OK);
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    assert(rg_video_vm_guest(&registry,b)==vm[1].memory.slot);
    assert(pal_vga_guest_vm_rebase(&vm[1],&shape,0,1,1)==PAL_VGA_GUEST_OK);
    assert(pal_vga_guest_vm_out(&vm[1],0x3c8u,1,123)==PAL_VGA_GUEST_OK);
    assert(pal_vga_guest_vm_out(&vm[1],0x3c9u,1,22)==PAL_VGA_GUEST_OK);
    assert(rg_video_vm_suspend(&registry,b)==RG_VIDEO_OK);
    assert(!rg_video_vm_guest(&registry,b) && rg_video_vm_view(&registry,b));
    assert(rg_video_vm_resume(&registry,b)==RG_VIDEO_OK);
    assert(rg_video_vm_guest(&registry,b)==vm[1].memory.slot);
    assert(pal_vga_guest_vm_out(&vm[1],0x3c9u,1,23)==PAL_VGA_GUEST_OK);
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    assert(rg_video_vm_select(&registry,&b)==RG_VIDEO_OK);
    assert(rg_video_vm_physical(&registry,b)==vm[1].memory.slot);
    assert(m.dac_pos==123u*3u+2u);
    guest_out(&live_access,0x3c9u,24);
    assert(m.dac[123*3]==22 && m.dac[123*3+1]==23 && m.dac[123*3+2]==24);
    assert(rg_video_vm_stop(&registry,b)==RG_VIDEO_OK);
    assert(!rg_video_vm_physical(&registry,b) && !rg_video_vm_guest(&registry,b));
    assert(rg_video_vm_view(&registry,b)==&clients[1].slot);
    assert(clients[1].image.regs.dac[123][2]==24);
    pal_vga_guest_vm_unbind(&vm[1]);
    stale=b;
    assert(rg_video_vm_destroy(&registry,b)==RG_VIDEO_OK);
    assert(!rg_video_vm_resolve(&registry,stale));
    assert(rg_video_vm_create(&registry,&entry[1],&clients[1].slot,&clients[1],101UL,0)==RG_VIDEO_OK);
    b=entry[1].ref;
    assert(bind_guest(&vm[1],1,et));
    assert(!rg_video_vm_guest(&registry,stale) && !rg_video_vm_view(&registry,b));
    /* Fresh image preparation is the adapter's responsibility; reuse
     * here is deliberate fixture setup, not an implicit registry copy. */
    assert(rg_video_vm_publish(&registry,b,1)==RG_VIDEO_OK);
    assert(rg_video_vm_ready(&registry,b)==RG_VIDEO_OK);
    assert(rg_video_vm_guest(&registry,b)==vm[1].memory.slot);
    assert(pal_vga_guest_vm_in(&vm[1],0x3da,1,&value)==PAL_VGA_GUEST_UNSUPPORTED);
    if(et) assert(pal_vga_guest_vm_out(&vm[1],0x3cd,1,0)==PAL_VGA_GUEST_OK);
    assert(pal_vga_guest_vm_read(&vm[1],0xa1237UL,&byte)==PAL_VGA_GUEST_OK);
    assert(rg_video_vm_stop(&registry,b)==RG_VIDEO_OK);
    pal_vga_guest_vm_unbind(&vm[1]);
    assert(rg_video_vm_destroy(&registry,b)==RG_VIDEO_OK);
    assert(rg_video_vm_stop(&registry,a)==RG_VIDEO_OK);
    pal_vga_guest_vm_unbind(&vm[0]);
    assert(rg_video_vm_destroy(&registry,a)==RG_VIDEO_OK);
}

typedef struct IoLookup {
    PAL_Win31GuestBinding selected;
    unsigned calls;
    int absent;
} IoLookup;

static const PAL_Win31GuestBinding *io_lookup(void *cookie,RG_VideoVmRef ref)
{
    IoLookup *map=cookie;
    assert(ref.handle==101UL);
    ++map->calls;
    return map->absent?0:&map->selected;
}
static int test_map_fence(void *cookie)
{
    RG_VideoMap *map=cookie;
    PAL_Win31IoTrap trap={0,101,4,0x3c8};
    assert(!rg_video_map_ready(map));
    assert(pal_win31_page_fault(map,101,0xa0)==PAL_WIN31_PAGE_DENIED);
    assert(pal_win31_io_dispatch(map,io_lookup,0,&trap)==PAL_WIN31_IO_DENIED);
    return 1;
}
static int test_map_arm(void *cookie,const RG_VideoVmRef *ref)
{
    RG_VideoMap *map=cookie;
    assert(!rg_video_map_ready(map));
    if(ref) assert(rg_video_vm_physical(map->registry,*ref));
    return 1;
}
static const RG_VideoMapOps test_map_ops={test_map_fence,test_map_arm};
static void io_event(const RG_VideoMap *mapping,IoLookup *map,
                     unsigned long handle,unsigned long kind,unsigned long port,
                     unsigned long eax,PAL_Win31IoResult result,unsigned long after)
{
    PAL_Win31IoTrap trap;
    trap.eax=eax; trap.ebx=handle; trap.ecx=kind; trap.edx=port;
    assert(pal_win31_io_dispatch(mapping,io_lookup,map,&trap)==result);
    assert(trap.ebx==handle && trap.ecx==kind && trap.edx==port && trap.eax==after);
}
/* Real v0248 registration gate, with host-only VMM service mocks.
 * No native descriptor is linked into this regression executable. */
static PAL_Win31VddNative entry_native;
static PAL_VgaResourcePorts entry_ports;
PAL_Win31VddControlContext pal_vdd_control_context;
const PAL_Win31VddIoContext pal_vdd_io_context={0};
static unsigned entry_versions,entry_systems,entry_assigned,entry_pages;
static unsigned entry_installed,entry_enabled,entry_routes;
static unsigned entry_route_result;
static unsigned long entry_active;
static PAL_Win31VddBus *entry_bus;
static unsigned bus_maps,bus_reads,bus_writes,bus_ports,bus_model;
static unsigned long bus_linear;
static rg_u8 bus_ram[65536UL];
unsigned long PAL_LIFE_CALL pal_vdd_os_map_resident_a000(void)
{
    assert(pal_vdd_control_context.stage==PAL_VDD_START_HOOKED &&
           pal_vdd_control_context.busy);
    ++bus_maps; return bus_linear;
}
unsigned PAL_LIFE_CALL pal_vdd_os_in8(unsigned p)
{
    ++bus_ports;
    return bus_model?mock_in(&m,p):0x5au;
}
void PAL_LIFE_CALL pal_vdd_os_out8(unsigned p,unsigned byte)
{
    ++bus_ports;
    if(bus_model) mock_out(&m,p,(rg_u8)byte);
}
void PAL_LIFE_CALL pal_vdd_os_read8s(unsigned long at,rg_u8 *buf,unsigned n)
{
    assert(at>=bus_linear && at-bus_linear+n<=65536UL);
    ++bus_reads;
    if(bus_model) assert(context_read(&m,(unsigned)(at-bus_linear),buf,n));
    else memcpy(buf,bus_ram+(at-bus_linear),n);
}
void PAL_LIFE_CALL pal_vdd_os_write8s(unsigned long at,const rg_u8 *buf,unsigned n)
{
    assert(at>=bus_linear && at-bus_linear+n<=65536UL);
    ++bus_writes;
    if(bus_model) assert(context_write(&m,(unsigned)(at-bus_linear),buf,n));
    else memcpy(bus_ram+(at-bus_linear),buf,n);
}
unsigned long PAL_LIFE_CALL pal_vdd_os_version(void)
{
    ++entry_versions; return 0x030aUL;
}
unsigned long PAL_LIFE_CALL pal_vdd_os_system(void)
{
    ++entry_systems; return 100UL;
}
int PAL_LIFE_CALL pal_vdd_os_query(unsigned long vm,unsigned long *b)
{
    unsigned i;
    assert(vm==0 || vm==100UL);
    for(i=0;i<PAL_VDD_PAGE_WORDS;++i) b[i]=0;
    if(!vm && entry_assigned) b[PAL_VDD_APERTURE_WORD]=PAL_VDD_APERTURE_MASK;
    return 1;
}
int PAL_LIFE_CALL pal_vdd_os_assign(void)
{
    assert(!entry_assigned); entry_assigned=1; return 1;
}
int PAL_LIFE_CALL pal_vdd_os_hook_page(unsigned p)
{
    assert(p==0xa0u+entry_pages && entry_assigned);
    ++entry_pages; return 1;
}
int PAL_LIFE_CALL pal_vdd_os_install_port(unsigned p)
{
    assert(entry_pages==32 && entry_installed==entry_enabled);
    assert(p==entry_ports.port[entry_installed]); ++entry_installed; return 1;
}
void PAL_LIFE_CALL pal_vdd_os_enable_global(unsigned p)
{
    assert(entry_installed==entry_enabled+1 && p==entry_ports.port[entry_enabled]);
    ++entry_enabled;
}
static int entry_attest(void *cookie,unsigned long vm,const PAL_VgaResourcePorts *p)
{
    assert(cookie==&entry_native && vm==100UL && p->count==entry_ports.count);
    return 1;
}
static unsigned entry_route(void *cookie,const PAL_VddControlFrame *f)
{
    assert(cookie==&entry_native && f->esi==0x12345678UL && f->edx==0xabcdef01UL);
    if(f->eax==PAL_VM_SYS_VM_INIT)
        assert(pal_vdd_control_context.stage==PAL_VDD_START_SYSTEM_INIT);
    if(entry_bus && f->eax==PAL_VM_DEVICE_INIT &&
       !pal_win31_vdd_bus_init(entry_bus,&pal_vdd_control_context))
        return PAL_VDD_CONTROL_VETO;
    ++entry_routes;
    return entry_route_result;
}
static void entry_reset(int et)
{
    memset(&entry_native,0,sizeof(entry_native));
    memset(&pal_vdd_control_context,0,sizeof(pal_vdd_control_context));
    entry_versions=entry_systems=entry_assigned=entry_pages=0;
    entry_installed=entry_enabled=entry_routes=0;
    entry_route_result=PAL_VDD_CONTROL_OK;
    assert(et?pal_et4k_resource_ports(&entry_ports):pal_vga_resource_ports_base(&entry_ports));
    pal_vdd_control_context.native=&entry_native;
    pal_vdd_control_context.ports=&entry_ports;
    pal_vdd_control_context.attest=entry_attest;
    pal_vdd_control_context.attest_cookie=&entry_native;
    pal_vdd_control_context.route=entry_route;
    pal_vdd_control_context.route_cookie=&entry_native;
}
static unsigned entry_control(unsigned long msg,unsigned long vm)
{
    PAL_VddControlFrame f;
    memset(&f,0,sizeof(f));
    f.eax=msg; f.ebx=vm; f.esi=0x12345678UL; f.edx=0xabcdef01UL;
    return pal_vdd_control_dispatch_native(&f);
}
static void entry_init(int et)
{
    entry_reset(et);
    assert(entry_control(PAL_VM_SYS_CRITICAL_INIT,100)==PAL_VDD_CONTROL_OK);
    assert(pal_vdd_control_context.stage==PAL_VDD_START_RESERVED && !entry_pages);
    assert(entry_control(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_OK);
    assert(pal_vdd_control_context.stage==PAL_VDD_START_HOOKED);
    assert(entry_control(PAL_VM_INIT_COMPLETE,100)==PAL_VDD_CONTROL_OK);
    assert(pal_vdd_control_context.stage==PAL_VDD_START_CHECKED);
    assert(entry_control(PAL_VM_SYS_VM_INIT,100)==PAL_VDD_CONTROL_OK);
    assert(pal_vdd_control_context.stage==PAL_VDD_START_SYSTEM);
    assert(entry_versions==2 && entry_systems==2 && entry_routes==4);
    assert(entry_pages==32 && entry_installed==entry_ports.count && entry_enabled==entry_installed);
}
static void entry_control_tests(void)
{
    entry_reset(0);
    assert(entry_control(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_VETO);
    assert(!entry_versions && !entry_routes && entry_native.closed);
    assert(entry_control(PAL_VM_SYS_CRITICAL_INIT,100)==PAL_VDD_CONTROL_VETO);
    assert(entry_control(PAL_VM_SYSTEM_EXIT,100)==PAL_VDD_CONTROL_OK && entry_routes==1);
    entry_reset(0);
    entry_route_result=PAL_VDD_CONTROL_VETO;
    assert(entry_control(PAL_VM_SYS_CRITICAL_INIT,100)==PAL_VDD_CONTROL_VETO);
    assert(entry_assigned && entry_native.closed && entry_versions==1);
    assert(entry_control(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_VETO && !entry_pages);
    entry_reset(0);
    assert(entry_control(PAL_VM_SYS_CRITICAL_INIT,100)==PAL_VDD_CONTROL_OK);
    assert(entry_control(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_OK);
    assert(entry_control(PAL_VM_INIT_COMPLETE,101)==PAL_VDD_CONTROL_VETO);
    assert(entry_native.closed && entry_routes==2 && entry_pages==32);
    entry_reset(0);
    assert(entry_control(PAL_VM_SYS_CRITICAL_INIT,100)==PAL_VDD_CONTROL_OK);
    assert(entry_control(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_OK);
    assert(entry_control(PAL_VM_INIT_COMPLETE,100)==PAL_VDD_CONTROL_OK);
    entry_route_result=PAL_VDD_CONTROL_VETO;
    assert(entry_control(PAL_VM_SYS_VM_INIT,100)==PAL_VDD_CONTROL_FATAL);
    assert(entry_native.closed && pal_vdd_control_context.stage==PAL_VDD_START_FAILED);
    entry_init(0);
    assert(entry_control(PAL_VM_CREATE,101)==PAL_VDD_CONTROL_OK && entry_routes==5);
    assert(entry_control(PAL_VM_SYS_VM_TERMINATE,100)==PAL_VDD_CONTROL_OK && entry_native.closed);
    assert(entry_control(PAL_VM_SYS_CRITICAL_EXIT,100)==PAL_VDD_CONTROL_OK);
    assert(entry_control(PAL_VM_SYS_VM_INIT,100)==PAL_VDD_CONTROL_FATAL);
    puts("PASS: real v0248 resource startup wired to DDB control envelope; ordered init, veto, fatal, forwarded lifecycle and shutdown");
}
static int entry_proof(void *cookie,unsigned long vm)
{
    assert(cookie==&entry_active);
    return entry_active==vm;
}
static void entry_io_tests(const RG_VideoMap *mapping,IoLookup *lookup,int et)
{
    PAL_Win31VddIoContext c;
    unsigned long acc=0xfedc0204UL;
    unsigned long ports=m.io_count,reads=m.aperture_reads,writes=m.aperture_writes;
    unsigned lookups=lookup->calls;
    memset(&c,0,sizeof(c));
    entry_init(et);
    c.native=&entry_native; c.map=mapping; c.lookup=io_lookup;
    c.lookup_cookie=lookup; c.proof_cookie=&entry_active;
    entry_active=101;
    assert(!pal_win31_vdd_io_complete(&c,&acc,101,12,0x3ce));
    c.verify_current=entry_proof;
    entry_active=100;
    assert(!pal_win31_vdd_io_complete(&c,&acc,101,12,0x3ce));
    assert(!pal_win31_vdd_io_complete(&c,&acc,100,12,0x3ce)); /* physical */
    entry_active=101;
    assert(!pal_win31_vdd_io_complete(&c,&acc,101,0x2c,0x3ce));
    assert(!pal_win31_vdd_io_complete(&c,&acc,101,12,0x3ca)); /* missing adjacent port */
    assert(!pal_win31_vdd_io_complete(&c,&acc,101,4,0x3bc)); /* unclaimed LPT */
    assert(acc==0xfedc0204UL && lookup->calls==lookups);
    assert(pal_win31_vdd_io_complete(&c,&acc,101,12,0x3ce));
    assert(acc==0xfedc0204UL && clients[1].image.regs.gc_index==4u);
    acc=0x89abcdefUL;
    assert(pal_win31_vdd_io_complete(&c,&acc,101,0,0x3ce) && acc==0x89abcd04UL);
    lookup->absent=1;
    assert(!pal_win31_vdd_io_complete(&c,&acc,101,0,0x3ce) && acc==0x89abcd04UL);
    lookup->absent=0;
    assert(entry_control(PAL_VM_SYSTEM_EXIT,100)==PAL_VDD_CONTROL_OK);
    assert(!pal_win31_vdd_io_complete(&c,&acc,101,0,0x3ce) && acc==0x89abcd04UL);
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    /* All subsequent existing checks keep their original lookup baseline. */
    lookup->calls=lookups;
}
/* Native boundary mocks, exercising the real registry/map, real control
 * gate and producer admission logic. No VMM or physical I/O here. */
static unsigned fence_scope, fence_reentry, fence_list, fence_queries;
static unsigned fence_closes, fence_traps, fence_reads, fence_loss;
static unsigned long fence_fail, fence_badpte;
static unsigned fence_partial, fence_badlow;
static unsigned vap_mode,vap_mapped,vap_badpte,vap_sets,vap_allocs,vap_reads;
static unsigned vap_badalloc,vap_badbuild,vap_badread,vap_setfail,vap_drift;
static unsigned long vap_current;
static unsigned vap_maps,vap_mapfail,vap_maploss,vap_authority,vap_proofloss,vap_rosterloss;
static unsigned vap_leak,vap_partial,vap_afterset,vap_containing,vap_corrupt_on_set;
static unsigned vap_page_reads,vap_reads_at_map;
static const RG_VideoMap *vap_map;
static PAL_VddDescriptor vap_desc;
static unsigned route_mode,route_maps,route_fail,route_bad,route_leak,route_partial;
static unsigned long route_pte[2][32];
int PAL_LIFE_CALL pal_vdd_os_map_owner_page(unsigned long vm,unsigned page)
{
    assert(route_mode && fence_scope && vm==vap_current &&
           (vm==100 || vm==101) && page>=0xa0 && page<=0xbf);
    ++route_maps;
    route_pte[vm-100][page-0xa0]=((unsigned long)page<<12)|7UL;
    if(route_bad) route_pte[vm-100][page-0xa0]^=0x1000UL;
    if(route_leak) route_pte[1-(vm-100)][0]=0xa0007UL;
    return !route_fail;
}
unsigned long PAL_LIFE_CALL pal_vdd_os_high_linear(unsigned long vm)
{
    assert(vap_mode && vm==100 && fence_scope);
    return vap_drift?0x201000UL:0x200000UL;
}
void PAL_LIFE_CALL pal_vdd_os_build_aperture(unsigned long base,PAL_VddDescriptor *d)
{
    assert(vap_mode && fence_scope && base==0x2a0000UL);
    d->low=0xffffUL; d->high=0x722aUL;
    if(vap_badbuild) d->high|=0x8000UL;
}
unsigned long PAL_LIFE_CALL pal_vdd_os_alloc_aperture(unsigned long vm,const PAL_VddDescriptor *d)
{
    assert(vap_mode && vm==100 && fence_scope && d->low==0xffffUL && d->high==0x722aUL);
    ++vap_allocs; vap_desc=*d;
    return vap_badalloc?8UL:0x27UL;
}
void PAL_LIFE_CALL pal_vdd_os_get_aperture(unsigned long vm,unsigned long sel,PAL_VddDescriptor *d)
{
    assert(vap_mode && vm==100 && sel==0x27UL && fence_scope);
    ++vap_reads; *d=vap_desc;
    d->high|=0x100UL; /* accessed bit can be set by CPU/VMM */
    if(vap_badread) d->low^=1;
}
int PAL_LIFE_CALL pal_vdd_os_set_aperture(unsigned long vm,unsigned long sel,const PAL_VddDescriptor *d)
{
    assert(vap_mode && vm==100 && sel==0x27UL && fence_scope);
    assert(d->low==0xffffUL && (d->high&~0x8000UL)==0x722aUL);
    ++vap_sets; vap_desc=*d;
    if(vap_corrupt_on_set && (d->high&0x8000UL)) vap_desc.low^=1;
    return !vap_setfail; /* model partial change even on failure */
}
int PAL_LIFE_CALL pal_vdd_os_map_a000(unsigned long vm)
{
    assert(vap_mode && vm==100 && vap_current==100 && fence_scope && vap_authority);
    assert(!vap_mapped && !(vap_desc.high&0x8000UL));
    ++vap_maps; vap_mapped=1; vap_reads_at_map=vap_page_reads;
    if(vap_maploss) fence_scope=0;
    if(vap_proofloss) vap_authority=0;
    if(vap_rosterloss) fence_list=2;
    return !vap_mapfail; /* mapping may have changed even on failure */
}
static int vap_proof(void *cookie,const RG_VideoMap *map,RG_VideoVmRef system)
{
    assert(vap_mode && cookie==&vap_authority && map==vap_map &&
           system.handle==100 && system.generation==map->registry->system->ref.generation);
    return vap_authority!=0;
}
unsigned long PAL_LIFE_CALL pal_vdd_sched_current(void)
{
    ++fence_queries; return vap_mode?vap_current:100UL;
}
unsigned long PAL_LIFE_CALL pal_vdd_sched_reentry(void)
{
    return fence_reentry;
}
unsigned long PAL_LIFE_CALL pal_vdd_sched_next(unsigned long vm)
{
    assert(vm==100 || vm==101);
    if(fence_list==1) return 100;
    if(fence_list==2) return 999;
    if(fence_list==3 && vm==101) return 101;
    return vm==100?101UL:100UL;
}
void PAL_LIFE_CALL pal_vdd_sched_critical(PAL_VddCritState *c)
{
    c->vm=100; c->claims=2; c->boosted=1;
}
int PAL_LIFE_CALL pal_vdd_os_close_v86(unsigned long vm)
{
    assert(vm==100 || vm==101);
    assert(fence_scope && !fence_reentry && !fence_reads);
    assert(fence_traps==fence_closes*entry_ports.count);
    ++fence_closes;
    if(vap_mode) {
        assert(vap_containing || !(vap_desc.high&0x8000UL)); /* normal revoke closes descriptor first */
        if(vm==100) vap_mapped=0;
    }
    if(fence_loss) fence_scope=0;
    return vm!=fence_fail;
}
void PAL_LIFE_CALL pal_vdd_os_trap_local(unsigned long vm,unsigned p)
{
    assert(vm==100 || vm==101);
    assert(fence_scope && fence_closes==1+fence_traps/entry_ports.count);
    assert(p==entry_ports.port[fence_traps%entry_ports.count]);
    ++fence_traps;
}
int PAL_LIFE_CALL pal_vdd_os_v86_ptes(unsigned long vm,unsigned long *ptes)
{
    unsigned i;
    assert(vm==100 || vm==101 || vm==0);
    if(route_mode) {
        unsigned long which=vm?vm:vap_current;
        assert(fence_scope && (which==100 || which==101));
        for(i=0;i<32u-(route_partial?1u:0u);++i) ptes[i]=route_pte[which-100][i];
        return 1;
    }
    if(vap_mode) {
        assert(fence_scope);
        ++vap_page_reads;
        for(i=0;i<PAL_VDD_APERTURE_COUNT-(vap_partial && vap_mapped?1:0);++i)
            ptes[i]=(vap_mapped && (vm==100 || (!vm && vap_current==100)) && i<16)?
                    ((0xa0UL+i)<<12)|0x67UL:0x12345000UL;
        if(vap_mapped && vap_badpte==1 && vm==100) ptes[15]^=0x1000UL;
        if(vap_mapped && vap_badpte==2 && !vm) ptes[15]&=~4UL;
        if(vap_leak==1 && vm==101) ptes[31]|=1UL; /* stale pre-grant mapping */
        if(vap_mapped && vap_leak==2 && vm==101) ptes[0]|=7UL;
        if(vap_mapped && vap_leak==3 && vm==100) ptes[16]|=1UL;
        if(vap_mapped && vap_afterset && (vap_desc.high&0x8000UL) && !vm)
            ptes[31]|=1UL;
        if(fence_closes==2 && fence_badlow && !vm) ptes[31]|=1UL;
        return 1;
    }
    assert(fence_scope && fence_closes==2 && fence_traps==2*entry_ports.count);
    assert((vm==0)==(fence_reads==2));
    ++fence_reads;
    for(i=0;i<PAL_VDD_APERTURE_COUNT-(fence_partial?1:0);++i)
        ptes[i]=0x12345000UL;
    if((vm && vm==fence_badpte) || (!vm && fence_badlow))
        ptes[31]|=1UL;
    return 1;
}
static int fence_proof(void *cookie,unsigned long current)
{
    assert(cookie==&fence_scope && current==(vap_mode?vap_current:100UL));
    return fence_scope!=0;
}
static void fence_reset(void)
{
    fence_scope=1;
    fence_reentry=fence_list=fence_queries=fence_closes=fence_traps=fence_reads=0;
    fence_loss=fence_partial=fence_badlow=0;
    fence_fail=fence_badpte=0;
}
static void owner_route_reset(void)
{
    fence_reset();
    route_mode=vap_mode=1; vap_current=100;
    route_maps=route_fail=route_bad=route_leak=route_partial=0;
    memset(route_pte,0,sizeof(route_pte));
    memset(&pal_vdd_page_route,0,sizeof(pal_vdd_page_route));
}
static void entry_owner_route_tests(RG_VideoMap *map,int et)
{
    PAL_Win31VddBus bus={0},bad={0};
    RG_VideoProducer producer={0};
    PAL_Win31VddFence f;
    PAL_VddFenceReport report;
    rg_u8 src[2]={0x19,0xa5},dst[2]={0,0};
    unsigned n;
    owner_route_reset();
    bus_linear=0x500000UL; bus_maps=bus_reads=bus_writes=bus_ports=bus_model=0;
    entry_bus=&bus; entry_init(et); entry_bus=0;
    assert(bus_maps==1 && bus.phase==PAL_VDD_BUS_IDLE);
    assert(!pal_win31_vdd_bus_init(&bus,&pal_vdd_control_context));
    assert(!pal_win31_vdd_bus_init(&bad,&pal_vdd_control_context) && bus_maps==1);
    assert(!bus.io.read(&bus,0,dst,1) && !bus_reads);
    assert(rg_video_producer_bind(&producer,map->registry));
    f.control=&pal_vdd_control_context; f.registry=map->registry;
    f.producer=&producer; f.scope=fence_proof; f.scope_cookie=&fence_scope;
    assert(pal_win31_vdd_bus_begin(&bus,&f));
    assert(bus.io.ports.in_port(&bus,0x3cc)==0x5au);
    bus.io.ports.out_port(&bus,0x3c4,2);
    assert(bus.io.write(&bus,65534u,src,2) && bus_writes==1 && !bus_reads);
    assert(bus.io.read(&bus,65534u,dst,2) && bus_reads==1 && !memcmp(src,dst,2));
    assert(pal_win31_vdd_bus_end(&bus,1) && bus.phase==PAL_VDD_BUS_IDLE);
    assert(pal_win31_vdd_bus_begin(&bus,&f));
    n=bus_ports; bus.io.ports.out_port(&bus,0x3bc,0);
    assert(bus.phase==PAL_VDD_BUS_FAULT && bus_ports==n);
    assert(!bus.io.write(&bus,0,src,1) && bus_writes==1);
    assert(!pal_win31_vdd_bus_end(&bus,1));
    pal_win31_vdd_bus_close(&bus);

    /* Actual physical system owner, exact A0 then BF, remains mapped
     * while owner runs; no LDT or per-render protocol. */
    assert(pal_win31_vdd_owner_page(&f,map,100,0xa0,&report)==PAL_VDD_FENCE_OWNER_PAGE);
    assert(route_maps==1 && report.modified==1 && report.verified==2 && report.low_verified);
    assert(pal_win31_vdd_owner_page(&f,map,100,0xbf,&report)==PAL_VDD_FENCE_OWNER_PAGE);
    assert(route_maps==2 && route_pte[0][0]==0xa0007UL && route_pte[0][31]==0xbf007UL);
    assert(pal_win31_vdd_owner_page(&f,map,100,0xbf,&report)==PAL_VDD_FENCE_READBACK);
    assert(pal_win31_vdd_owner_page(&f,map,100,0xc0,&report)==PAL_VDD_FENCE_INPUT);
    vap_current=101;
    assert(pal_win31_vdd_owner_page(&f,map,101,0xa0,&report)==PAL_VDD_FENCE_SCOPE);
    vap_current=100; assert(route_maps==2);
    /* Nonowner leaked PTE blocks native mutation. */
    route_pte[1][0]=0xa0007UL;
    assert(pal_win31_vdd_owner_page(&f,map,100,0xa1,&report)==PAL_VDD_FENCE_READBACK && route_maps==2);
    owner_route_reset(); route_partial=1;
    assert(pal_win31_vdd_owner_page(&f,map,100,0xa1,&report)==PAL_VDD_FENCE_READBACK && !route_maps);
    owner_route_reset(); route_bad=1;
    assert(pal_win31_vdd_owner_page(&f,map,100,0xa1,&report)==PAL_VDD_FENCE_READBACK && route_maps==1);
    owner_route_reset(); route_leak=1;
    assert(pal_win31_vdd_owner_page(&f,map,100,0xa1,&report)==PAL_VDD_FENCE_READBACK && route_maps==1);
    owner_route_reset(); route_fail=1;
    assert(pal_win31_vdd_owner_page(&f,map,100,0xa1,&report)==PAL_VDD_FENCE_MODIFY && route_maps==1);
    owner_route_reset();
    pal_vdd_page_route.fence=&f; pal_vdd_page_route.map=map;
    assert(pal_vdd_page_resolve_native(0xb8,100));
    assert(!pal_vdd_page_resolve_native(0xb8,100) && pal_vdd_page_route.failed);
    assert(!pal_vdd_page_resolve_native(0xb9,100) && route_maps==1);
    owner_route_reset(); route_mode=vap_mode=0;
    puts("PASS: documented resident VGA R0 bus and owner-only native demand page mapper; range, inventory, alias audits and terminal fault");
}
static void entry_guest_owner_page_test(RG_VideoMap *map,int et)
{
    RG_VideoProducer producer={0};
    PAL_Win31VddFence f;
    PAL_VddFenceReport report;
    owner_route_reset(); entry_init(et);
    vap_current=101;
    assert(rg_video_producer_bind(&producer,map->registry));
    f.control=&pal_vdd_control_context; f.registry=map->registry;
    f.producer=&producer; f.scope=fence_proof; f.scope_cookie=&fence_scope;
    assert(pal_win31_vdd_owner_page(&f,map,101,0xb8,&report)==PAL_VDD_FENCE_OWNER_PAGE);
    assert(route_pte[1][0x18]==0xb8007UL && !route_pte[0][0x18] && route_maps==1);
    owner_route_reset(); route_mode=vap_mode=0;
    puts("PASS: native page resolver permits switched foreground DOS VM, not former system owner");
}
static void entry_aperture_tests(RG_VideoMap *mapping,int et)
{
    RG_VideoProducer producer={0};
    PAL_Win31VddFence f;
    PAL_VddFenceReport report;
    PAL_Win31VddAperture a;
    PAL_VddApertureResult result,want;
    unsigned long token,ports=m.io_count,reads=m.aperture_reads,writes=m.aperture_writes;
    enum { NORMAL, BAD_BUILD, BAD_ALLOC, BAD_READ, STALE_GENERATION, BASE_DRIFT,
           FOREIGN_CURRENT, BUSY_MAP, WRONG_ROSTER, STALE_GUEST, BAD_HIGH_FRAME, BAD_LOW_FLAGS,
           GUEST_LEAK, SYSTEM_B000_LEAK, SHORT_PTES, MAP_FAIL, SCOPE_LOST,
           AUTHORITY_LOST, ROSTER_LOST, SET_FAIL, SET_CORRUPT, POST_SET_LEAK, CLOSE_FAIL,
           FENCE_FAIL, CONTAIN_FAIL, CONTAIN_UNKNOWN_DESC, CASE_COUNT };
    unsigned scenario;
    entry_init(et);
    assert(rg_video_producer_bind(&producer,mapping->registry));
    f.control=&pal_vdd_control_context; f.registry=mapping->registry;
    f.producer=&producer; f.scope=fence_proof; f.scope_cookie=&fence_scope;
    vap_mode=1; vap_map=mapping;
    for(scenario=0;scenario<CASE_COUNT;++scenario) {
        vap_current=100;
        memset(&a,0,sizeof(a)); fence_reset();
        vap_mapped=vap_badpte=vap_sets=vap_allocs=vap_reads=0;
        vap_maps=vap_mapfail=vap_maploss=vap_proofloss=vap_rosterloss=0;
        vap_badalloc=vap_badbuild=vap_badread=vap_setfail=vap_drift=0;
        vap_leak=vap_partial=vap_afterset=vap_containing=vap_corrupt_on_set=0;
        vap_page_reads=vap_reads_at_map=0; vap_authority=1;
        if(scenario==BAD_BUILD) vap_badbuild=1;
        if(scenario==BAD_ALLOC) vap_badalloc=1;
        if(scenario==BAD_READ) vap_badread=1;
        assert(rg_video_producer_open(&producer,mapping));
        assert(rg_video_producer_enter(&producer,&token));
        assert(pal_win31_vdd_aperture_alloc(&a,&f,mapping)==PAL_VAP_DEFER && !vap_allocs);
        assert(!rg_video_producer_drain(&producer));
        assert(rg_video_producer_leave(&producer,token));
        fence_scope=0;
        assert(pal_win31_vdd_aperture_alloc(&a,&f,mapping)==PAL_VAP_SCOPE && !vap_allocs);
        fence_scope=1; vap_mapped=1;
        assert(pal_win31_vdd_aperture_alloc(&a,&f,mapping)==PAL_VAP_MAPPING && !vap_allocs);
        vap_mapped=0;
        if(scenario==BAD_BUILD || scenario==BAD_ALLOC || scenario==BAD_READ) {
            assert(pal_win31_vdd_aperture_alloc(&a,&f,mapping)==
                   (scenario==BAD_ALLOC?PAL_VAP_ALLOC:PAL_VAP_DESCRIPTOR));
            assert(a.state==PAL_VAP_FAULT && vap_allocs==(scenario!=BAD_BUILD) && !vap_maps);
            assert(pal_win31_vdd_aperture_alloc(&a,&f,mapping)==PAL_VAP_INPUT);
            continue;
        }
        assert(pal_win31_vdd_aperture_alloc(&a,&f,mapping)==PAL_VAP_OK);
        assert(a.state==PAL_VAP_CLOSED && a.selector==0x27UL && vap_allocs==1);
        assert(pal_win31_vdd_aperture_open(&a,vap_proof,&vap_authority,&report)==PAL_VAP_INPUT);
        assert(pal_win31_vdd_aperture_fence(&a,&report)==PAL_VAP_OK);
        assert(a.state==PAL_VAP_FENCED && report.verified==2 && !vap_sets);
        fence_reset(); vap_page_reads=0;
        assert(rg_video_producer_open(&producer,mapping));
        assert(rg_video_producer_enter(&producer,&token));
        assert(pal_win31_vdd_aperture_open(&a,vap_proof,&vap_authority,&report)==PAL_VAP_DEFER);
        assert(!rg_video_producer_drain(&producer));
        assert(rg_video_producer_leave(&producer,token));
        /* Admission denial has no native mapping/descriptor side effects. */
        assert(pal_win31_vdd_aperture_open(&a,0,0,&report)==PAL_VAP_AUTHORITY);
        vap_authority=0;
        assert(pal_win31_vdd_aperture_open(&a,vap_proof,&vap_authority,&report)==PAL_VAP_AUTHORITY);
        vap_authority=1;
        assert(a.state==PAL_VAP_FENCED && !vap_maps && !vap_sets && !vap_page_reads);
        if(scenario==STALE_GENERATION) ++a.system.generation;
        if(scenario==BASE_DRIFT) vap_drift=1;
        if(scenario==FOREIGN_CURRENT) {
            vap_current=101;
            assert(pal_win31_vdd_aperture_open(&a,vap_proof,&vap_authority,&report)==PAL_VAP_IDENTITY);
            vap_current=100;
        }
        if(scenario==BUSY_MAP) {
            mapping->phase=RG_MAP_BUSY;
            assert(pal_win31_vdd_aperture_open(&a,vap_proof,&vap_authority,&report)==PAL_VAP_IDENTITY);
            mapping->phase=RG_MAP_READY;
        }
        if(scenario==WRONG_ROSTER) fence_list=2;
        if(scenario==STALE_GUEST) vap_leak=1;
        if(scenario==BAD_HIGH_FRAME) vap_badpte=1;
        if(scenario==BAD_LOW_FLAGS) vap_badpte=2;
        if(scenario==GUEST_LEAK) vap_leak=2;
        if(scenario==SYSTEM_B000_LEAK) vap_leak=3;
        if(scenario==SHORT_PTES) vap_partial=1;
        if(scenario==MAP_FAIL || scenario==CONTAIN_FAIL || scenario==CONTAIN_UNKNOWN_DESC) vap_mapfail=1;
        if(scenario==SCOPE_LOST) vap_maploss=1;
        if(scenario==AUTHORITY_LOST) vap_proofloss=1;
        if(scenario==ROSTER_LOST) vap_rosterloss=1;
        if(scenario==SET_FAIL) vap_setfail=1;
        if(scenario==SET_CORRUPT) vap_corrupt_on_set=1;
        if(scenario==POST_SET_LEAK) vap_afterset=1;
        want=PAL_VAP_OK;
        if(scenario==STALE_GENERATION || scenario==BASE_DRIFT) want=PAL_VAP_IDENTITY;
        if(scenario==WRONG_ROSTER || scenario==ROSTER_LOST || scenario==STALE_GUEST || scenario==BAD_HIGH_FRAME || scenario==BAD_LOW_FLAGS ||
           scenario==GUEST_LEAK || scenario==SYSTEM_B000_LEAK || scenario==SHORT_PTES ||
           scenario==POST_SET_LEAK) want=PAL_VAP_MAPPING;
        if(vap_mapfail) want=PAL_VAP_GRANT;
        if(scenario==SCOPE_LOST) want=PAL_VAP_SCOPE;
        if(scenario==AUTHORITY_LOST) want=PAL_VAP_AUTHORITY;
        if(scenario==SET_FAIL || scenario==SET_CORRUPT) want=PAL_VAP_DESCRIPTOR;
        result=pal_win31_vdd_aperture_open(&a,vap_proof,&vap_authority,&report);
        assert(result==want);
        if(want!=PAL_VAP_OK) {
            assert(a.state==PAL_VAP_FAULT);
            if(scenario==STALE_GENERATION || scenario==BASE_DRIFT || scenario==STALE_GUEST || scenario==WRONG_ROSTER) {
                assert(!vap_maps && !a.raw_may_be_mapped && !vap_sets);
                if(scenario==WRONG_ROSTER) assert(report.result==PAL_VDD_FENCE_ROSTER);
                if(scenario==STALE_GUEST)
                    assert(report.result==PAL_VDD_FENCE_READBACK && report.vm==101 && report.page==0xbf);
                continue;
            }
            assert(vap_maps==1 && a.raw_may_be_mapped && vap_reads_at_map==3);
            if(scenario==SCOPE_LOST || scenario==AUTHORITY_LOST || scenario==ROSTER_LOST || vap_mapfail)
                assert(vap_page_reads==vap_reads_at_map && !vap_sets);
            else if(scenario==SET_FAIL || scenario==SET_CORRUPT || scenario==POST_SET_LEAK)
                assert(vap_sets==1);
            else assert(!vap_sets);
            if(scenario==ROSTER_LOST) assert(report.result==PAL_VDD_FENCE_ROSTER);
            if(scenario==GUEST_LEAK) assert(report.vm==101 && report.page==0xa0);
            if(scenario==SYSTEM_B000_LEAK) assert(report.vm==100 && report.page==0xb0);
            if(scenario==BAD_HIGH_FRAME || scenario==BAD_LOW_FLAGS) assert(report.page==0xaf);
            if(scenario==SHORT_PTES || scenario==POST_SET_LEAK) assert(report.page==0xbf);
            assert(pal_win31_vdd_aperture_open(&a,vap_proof,&vap_authority,&report)==PAL_VAP_INPUT);
            /* Explicit containment is one-way: never reopen or recycle. */
            if(scenario==SCOPE_LOST) {
                assert(pal_win31_vdd_aperture_contain(&a,&report)==PAL_VAP_SCOPE && !a.contain_attempted);
                fence_scope=1; /* simulated independently re-established scope */
            }
            vap_setfail=vap_corrupt_on_set=vap_leak=vap_partial=vap_afterset=vap_badpte=0;
            vap_containing=1; fence_reset();
            if(scenario==CONTAIN_FAIL) fence_fail=100;
            if(scenario==CONTAIN_UNKNOWN_DESC) { vap_desc.low^=1; vap_desc.high|=0x8000UL; }
            result=pal_win31_vdd_aperture_contain(&a,&report);
            if(scenario==CONTAIN_FAIL) {
                assert(result==PAL_VAP_V86 && a.raw_may_be_mapped);
            } else {
                assert(result==((scenario==SET_CORRUPT || scenario==CONTAIN_UNKNOWN_DESC)?
                                PAL_VAP_DESCRIPTOR:PAL_VAP_CONTAINED));
                assert(!a.raw_may_be_mapped && !vap_mapped && report.low_verified);
            }
            assert(a.state==PAL_VAP_FAULT && a.contain_attempted);
            assert(pal_win31_vdd_aperture_contain(&a,&report)==PAL_VAP_INPUT);
            continue;
        }
        assert(a.state==PAL_VAP_OPEN && vap_maps==1 && a.raw_may_be_mapped &&
               vap_sets==1 && (vap_desc.high&0x8000UL) && vap_page_reads==9);
        assert(report.result==PAL_VDD_FENCE_SYSTEM_A000 && report.verified==2 &&
               report.low_verified && !report.trap_requests && !fence_closes);
        assert(rg_video_producer_open(&producer,mapping));
        assert(rg_video_producer_enter(&producer,&token));
        assert(pal_win31_vdd_aperture_fence(&a,&report)==PAL_VAP_DEFER && vap_sets==1);
        assert(!rg_video_producer_drain(&producer));
        assert(rg_video_producer_leave(&producer,token));
        if(scenario==CLOSE_FAIL) vap_setfail=1;
        if(scenario==FENCE_FAIL) fence_badlow=1;
        if(scenario==CLOSE_FAIL || scenario==FENCE_FAIL) {
            assert(pal_win31_vdd_aperture_fence(&a,&report)==
                   (scenario==CLOSE_FAIL?PAL_VAP_DESCRIPTOR:PAL_VAP_V86));
            assert(a.state==PAL_VAP_FAULT && vap_sets==2 && a.raw_may_be_mapped);
            assert(fence_closes==(scenario==CLOSE_FAIL?0:2));
            fence_reset(); vap_setfail=0; vap_containing=1;
            assert(pal_win31_vdd_aperture_contain(&a,&report)==PAL_VAP_CONTAINED);
            assert(a.state==PAL_VAP_FAULT && !a.raw_may_be_mapped);
            continue;
        }
        if(scenario==FOREIGN_CURRENT) vap_current=101;
        assert(pal_win31_vdd_aperture_fence(&a,&report)==PAL_VAP_OK);
        assert(report.current==vap_current);
        vap_current=100;
        assert(a.state==PAL_VAP_FENCED && vap_sets==2 && !vap_mapped &&
               !a.raw_may_be_mapped && !(vap_desc.high&0x8000UL) && report.low_verified);
        fence_reset();
        assert(pal_win31_vdd_aperture_open(&a,vap_proof,&vap_authority,&report)==PAL_VAP_OK &&
               vap_allocs==1 && vap_maps==2);
        assert(pal_win31_vdd_aperture_fence(&a,&report)==PAL_VAP_OK);
    }
    vap_mode=0; fence_reset();
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    printf("PASS: bounded physical PM grant (%s): exact all-VM PTE audits, fixed physical aperture, authority, partial containment and ordered revoke\n",et?"ET4000":"VGA");
}
static void entry_fence_tests(const RG_VideoMap *mapping,int et)
{
    RG_VideoProducer producer={0};
    PAL_Win31VddFence c;
    PAL_VddFenceReport report;
    unsigned long token=0,other=0x1234UL,first,second;
    unsigned long ports=m.io_count,reads=m.aperture_reads,writes=m.aperture_writes;
    unsigned k;
    entry_init(et);
    assert(rg_video_producer_bind(&producer,mapping->registry));
    assert(!rg_video_producer_bind(&producer,mapping->registry));
    assert(rg_video_producer_drained(&producer,mapping->registry));
    assert(rg_video_producer_open(&producer,mapping));
    assert(rg_video_producer_enter(&producer,&token) && token==1);
    assert(!rg_video_producer_enter(&producer,&other) && other==0x1234UL);
    assert(!rg_video_producer_drain(&producer) && rg_video_producer_active(&producer,token));
    assert(!rg_video_producer_enter(&producer,&other) && other==0x1234UL);
    c.control=&pal_vdd_control_context; c.registry=mapping->registry;
    c.producer=&producer; c.scope=fence_proof; c.scope_cookie=&fence_scope;
    fence_reset();
    assert(pal_win31_vdd_fence_v86(&c,&report)==PAL_VDD_FENCE_DEFER);
    assert(!fence_queries && !fence_closes);
    assert(!rg_video_producer_leave(&producer,token+1));
    assert(rg_video_producer_leave(&producer,token));
    assert(rg_video_producer_drained(&producer,mapping->registry));
    assert(!rg_video_producer_leave(&producer,token));
    pal_vdd_control_context.stage=PAL_VDD_START_CHECKED;
    assert(pal_win31_vdd_fence_v86(&c,&report)==PAL_VDD_FENCE_INPUT && !fence_queries);
    pal_vdd_control_context.stage=PAL_VDD_START_SYSTEM_INIT;
    assert(pal_win31_vdd_fence_v86(&c,&report)==PAL_VDD_FENCE_V86_CLOSED);
    assert(report.expected==2 && report.attempted==2 && report.modified==2 &&
           report.verified==2 && report.low_verified && report.trap_requests==2*entry_ports.count);
    assert(report.critical.vm==100 && report.critical.claims==2 && report.critical.boosted==1);
    assert(fence_closes==2 && fence_reads==3 && report.current==100);
    pal_vdd_control_context.stage=PAL_VDD_START_SYSTEM;
    fence_reset(); fence_scope=0;
    assert(pal_win31_vdd_fence_v86(&c,&report)==PAL_VDD_FENCE_SCOPE && !fence_closes);
    fence_reset(); fence_reentry=1;
    assert(pal_win31_vdd_fence_v86(&c,&report)==PAL_VDD_FENCE_SCOPE && !fence_closes);
    for(k=1;k<=3;++k) {
        fence_reset(); fence_list=k;
        assert(pal_win31_vdd_fence_v86(&c,&report)==PAL_VDD_FENCE_ROSTER && !fence_closes);
        assert(!report.attempted && !report.trap_requests);
    }
    first=c.registry->head->ref.handle;
    second=c.registry->head->next->ref.handle;
    fence_reset(); fence_fail=first;
    assert(pal_win31_vdd_fence_v86(&c,&report)==PAL_VDD_FENCE_MODIFY);
    assert(report.vm==first && report.attempted==1 && !report.modified && !report.trap_requests);
    fence_reset(); fence_fail=second;
    assert(pal_win31_vdd_fence_v86(&c,&report)==PAL_VDD_FENCE_MODIFY);
    assert(report.vm==second && report.attempted==2 && report.modified==1 &&
           report.trap_requests==entry_ports.count && !report.verified);
    fence_reset(); fence_loss=1;
    assert(pal_win31_vdd_fence_v86(&c,&report)==PAL_VDD_FENCE_SCOPE);
    assert(report.modified==1 && !report.trap_requests && fence_closes==1 && !fence_reads);
    fence_reset(); fence_partial=1;
    assert(pal_win31_vdd_fence_v86(&c,&report)==PAL_VDD_FENCE_READBACK);
    assert(report.vm==first && report.page==0xbf && !report.verified);
    fence_reset(); fence_badpte=second;
    assert(pal_win31_vdd_fence_v86(&c,&report)==PAL_VDD_FENCE_READBACK);
    assert(report.vm==second && report.page==0xbf && report.verified==1 && !report.low_verified);
    fence_reset(); fence_badlow=1;
    assert(pal_win31_vdd_fence_v86(&c,&report)==PAL_VDD_FENCE_READBACK);
    assert(report.vm==100 && report.page==0xbf && report.verified==2 && !report.low_verified);
    assert(rg_video_producer_open(&producer,mapping));
    assert(rg_video_producer_enter(&producer,&other) && other==2);
    assert(!rg_video_producer_leave(&producer,token));
    assert(rg_video_producer_leave(&producer,other) && rg_video_producer_drain(&producer));
    rg_video_producer_fault(&producer);
    assert(!rg_video_producer_open(&producer,mapping) && !rg_video_producer_drain(&producer));
    assert(!rg_video_producer_drained(&producer,mapping->registry));
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    puts("PASS: producer drain and native V86 fence: actual registry, roster, partial failures, readback, no physical I/O");
}
/* Only the test supplies the unresolved native context. Production
 * selection and identity proof deliberately do not exist yet. */
const PAL_Win31VddPmContext pal_vdd_pm_context={0};
typedef struct PmLoop {
    PAL_Win31VddPmContext server;
    PAL_PmClient *client;
    PAL_Win31VddAperture aperture;
    PAL_Win31VddFence fence;
    RG_VideoTransition local_transition;
    PAL_Win31VddInterval interval;
    unsigned proof,queries,calls,mode,complete,completion_checks;
    unsigned long vm;
} PmLoop;
static int pm_proof(void *cookie,unsigned long vm,const PAL_VddPmFrame *f)
{
    PmLoop *p=(PmLoop *)cookie;
    assert(f && vm==p->vm);
    ++p->queries;
    return p->proof!=0;
}
static void pm_frame(PAL_VddPmFrame *f,const PAL_PmWords *w)
{
    f->eax=0x12340000UL|w->ax; f->ebx=0x23450000UL|w->bx;
    f->ecx=0x34560000UL|w->cx; f->edx=0x45670000UL|w->dx;
    f->esi=0x56780000UL|w->si; f->edi=0x67890000UL|w->di;
    f->ebp=0x99887766UL; f->reserved=0xaabbccddUL;
}
static void pm_preserved(const PAL_VddPmFrame *f)
{
    assert((f->eax&~0xffffUL)==0x12340000UL &&
           (f->ebx&~0xffffUL)==0x23450000UL &&
           (f->ecx&~0xffffUL)==0x34560000UL &&
           (f->edx&~0xffffUL)==0x45670000UL &&
           (f->esi&~0xffffUL)==0x56780000UL &&
           (f->edi&~0xffffUL)==0x67890000UL &&
           f->ebp==0x99887766UL && f->reserved==0xaabbccddUL);
}
static int pm_loop(void *cookie,PAL_PmWords *w)
{
    PmLoop *p=(PmLoop *)cookie;
    PAL_VddPmFrame f,old;
    ++p->calls;
    pm_frame(&f,w); old=f;
    {
        int result=pal_win31_vdd_pm_reply(&p->server,p->vm,&f);
        assert(result);
        if(result==2) { assert(!memcmp(&f,&old,sizeof(f))); return 0; }
    }
    pm_preserved(&f);
    if(p->mode==1) return 0; /* reply lost AFTER actual server operation */
    if(p->mode==2) { /* nested entry during uncertain call */
        assert(pal_pm_client_begin(p->client)==PAL_PM_BEGIN_FAULT);
    }
    w->ax=(unsigned short)f.eax; w->bx=(unsigned short)f.ebx;
    w->cx=(unsigned short)f.ecx; w->dx=(unsigned short)f.edx;
    w->si=(unsigned short)f.esi; w->di=(unsigned short)f.edi;
    if(p->mode==3) w->ax=PAL_PM_REQUEST; /* malformed reply */
    if(p->mode==4) w->si^=1u; /* wrong token */
    if(p->mode==5) w->cx=PAL_PM_VERSION; /* invalid old-style ENTER selector */
    if(p->mode==6) w->cx=0; /* malformed reply version */
    return 1;
}
static int pm_grant(void *cookie,const RG_VideoMap *map,RG_VideoVmRef system)
{
    PmLoop *p=(PmLoop *)cookie;
    assert(p->server.map==map);
    return vap_proof(&vap_authority,map,system);
}
static int pm_complete(void *cookie,RG_VideoVmRef system,unsigned long token)
{
    PmLoop *p=(PmLoop *)cookie;
    assert(system.handle==100 && token==p->server.producer->active);
    assert(p->aperture.state==PAL_VAP_OPEN && vap_mapped);
    assert(!pal_pm_client_window(p->client)); /* already completing locally */
    ++p->completion_checks;
    return p->complete!=0;
}
static void pm_setup(PmLoop *p,RG_VideoProducer *g,
                     RG_VideoMap *map,PAL_PmClient *c,RG_VideoTransition *transition)
{
    PAL_VddFenceReport report;
    memset(p,0,sizeof(*p)); memset(g,0,sizeof(*g)); memset(c,0,sizeof(*c));
    assert(rg_video_producer_bind(g,map->registry));
    if(!transition) transition=&p->local_transition;
    assert(rg_video_transition_bind(transition,map,g));
    p->server.control=&pal_vdd_control_context;
    p->server.map=map; p->server.producer=g;
    p->server.proof=pm_proof; p->server.proof_cookie=p;
    p->vm=100; p->proof=p->complete=1; p->client=c;
    vap_mode=1; vap_map=map; vap_current=100;
    vap_mapped=vap_badpte=vap_sets=vap_allocs=vap_reads=0;
    vap_maps=vap_mapfail=vap_maploss=vap_proofloss=vap_rosterloss=0;
    vap_badalloc=vap_badbuild=vap_badread=vap_setfail=vap_drift=0;
    vap_leak=vap_partial=vap_afterset=vap_containing=vap_corrupt_on_set=0;
    vap_page_reads=vap_reads_at_map=0; vap_authority=1;
    fence_reset();
    p->fence.control=&pal_vdd_control_context; p->fence.registry=map->registry;
    p->fence.producer=g; p->fence.scope=fence_proof; p->fence.scope_cookie=&fence_scope;
    assert(pal_win31_vdd_aperture_alloc(&p->aperture,&p->fence,map)==PAL_VAP_OK);
    assert(pal_win31_vdd_aperture_fence(&p->aperture,&report)==PAL_VAP_OK);
    assert(!pal_win31_vdd_interval_bind(&p->interval,&p->aperture,transition,0,pm_complete,p));
    assert(pal_win31_vdd_interval_bind(&p->interval,&p->aperture,transition,pm_grant,pm_complete,p));
    assert(!pal_win31_vdd_interval_bind(&p->interval,&p->aperture,transition,pm_grant,pm_complete,p));
    p->server.interval=&p->interval;
    fence_reset();
}
static void pm_closed(const PmLoop *loop)
{
    assert(pal_win31_vdd_interval_idle(&loop->interval));
    assert(!vap_mapped && !(vap_desc.high&0x8000UL) &&
           !loop->aperture.raw_may_be_mapped && !pal_pm_client_window(loop->client));
}
static void entry_pm_tests(RG_VideoMap *mapping,int et)
{
    PAL_PmClient c;
    RG_VideoProducer g;
    PmLoop loop;
    PAL_VddPmFrame f,old;
    PAL_PmWords w;
    PAL_VddFenceReport fr;
    unsigned i,calls,sets;
    unsigned long token;
    unsigned long ports=m.io_count,reads=m.aperture_reads,writes=m.aperture_writes;
    entry_init(et);
    pm_setup(&loop,&g,mapping,&c,0);
    w.ax=1; w.bx=PAL_PM_TAG; w.cx=PAL_PM_VERSION; w.dx=PAL_PM_ENTER;
    w.si=w.di=0;
    pm_frame(&f,&w); old=f;
    assert(!pal_win31_vdd_pm_reply(&loop.server,100,&f));
    assert(!memcmp(&f,&old,sizeof(f)) && !loop.queries);
    w.ax=PAL_PM_REQUEST; w.bx=0;
    pm_frame(&f,&w); old=f;
    assert(!pal_win31_vdd_pm_reply(&loop.server,100,&f));
    assert(!memcmp(&f,&old,sizeof(f)) && !loop.queries);
    w.bx=PAL_PM_TAG;
    loop.proof=0; pm_frame(&f,&w);
    assert(pal_win31_vdd_pm_reply(&loop.server,100,&f));
    assert((unsigned short)f.edx==PAL_PM_DENIED && !g.active);
    pm_preserved(&f);
    loop.proof=1; loop.vm=101; pm_frame(&f,&w);
    assert(pal_win31_vdd_pm_reply(&loop.server,101,&f));
    assert((unsigned short)f.edx==PAL_PM_DENIED && !g.active);
    loop.vm=100; pal_vdd_control_context.stage=PAL_VDD_START_SYSTEM_INIT;
    pm_frame(&f,&w);
    assert(pal_win31_vdd_pm_reply(&loop.server,100,&f) &&
           (unsigned short)f.edx==PAL_PM_DENIED && !g.active);
    pal_vdd_control_context.stage=PAL_VDD_START_SYSTEM;
    loop.server.interval=0; pm_frame(&f,&w);
    assert(pal_win31_vdd_pm_reply(&loop.server,100,&f) &&
           (unsigned short)f.edx==PAL_PM_DENIED && !g.active && !vap_maps);
    loop.server.interval=&loop.interval;
    w.cx=1; pm_frame(&f,&w); /* v1 admission-only protocol refused */
    assert(pal_win31_vdd_pm_reply(&loop.server,100,&f) &&
           (unsigned short)f.edx==PAL_PM_BAD && !g.active);
    w.cx=PAL_PM_VERSION; w.di=1; pm_frame(&f,&w);
    assert(pal_win31_vdd_pm_reply(&loop.server,100,&f) &&
           (unsigned short)f.edx==PAL_PM_BAD && !g.active);
    w.dx=999; w.di=0; pm_frame(&f,&w);
    assert(pal_win31_vdd_pm_reply(&loop.server,100,&f) &&
           (unsigned short)f.edx==PAL_PM_BAD && !g.active);
    assert(!vap_maps && !vap_sets);
    assert(pal_pm_client_bind(&c,pm_loop,&loop));
    assert(!pal_pm_client_bind(&c,pm_loop,&loop));
    pm_closed(&loop);
    vap_authority=0;
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_DEFER && !g.active);
    assert(c.phase==PAL_PM_CLIENT_IDLE && !vap_maps);
    pm_closed(&loop); vap_authority=1;
    /* Token and selector issued only after physical grant. */
    g.last_token=0x1234fffeUL;
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_GRANTED &&
           c.token==0x1234ffffUL && g.active==c.token);
    assert(pal_pm_client_window(&c)==0x27u && vap_mapped &&
           pal_win31_vdd_interval_active(&loop.interval) && vap_maps==1);
    calls=loop.calls; sets=vap_sets;
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_FAULT && loop.calls==calls);
    assert(pal_pm_client_active(&c) && pal_pm_client_window(&c)==0x27u);
    w.dx=PAL_PM_ENTER; w.si=w.di=0; pm_frame(&f,&w);
    assert(pal_win31_vdd_pm_reply(&loop.server,100,&f) &&
           (unsigned short)f.edx==PAL_PM_FAULT && g.active==c.token && vap_sets==sets);
    w.dx=PAL_PM_LEAVE; w.si=0xfffeu; w.di=0x1234u;
    pm_frame(&f,&w);
    assert(pal_win31_vdd_pm_reply(&loop.server,100,&f) &&
           (unsigned short)f.edx==PAL_PM_FAULT && g.active==c.token && !loop.completion_checks);
    assert(!rg_video_producer_drain(&g) && g.phase==RG_PRODUCER_DRAINING);
    assert(pal_win31_vdd_aperture_fence(&loop.aperture,&fr)==PAL_VAP_DEFER);
    assert(pal_pm_client_finish(&c,1) && !g.active && c.phase==PAL_PM_CLIENT_IDLE);
    assert(loop.completion_checks==1 && vap_sets==2 && vap_maps==1);
    pm_closed(&loop);
    fence_reset();
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_GRANTED && c.token==0x12350000UL);
    assert(pal_pm_client_finish(&c,1) && vap_maps==2 && vap_allocs==1);
    pm_closed(&loop);
    /* Independent simulated sessions, never reset a running native
     * context. Uncertain ENTER leaves active lease/mapping, but client
     * never receives a locally usable selector. No blind release. */
    for(i=1;i<=6;++i) {
        pm_setup(&loop,&g,mapping,&c,0);
        assert(pal_pm_client_bind(&c,pm_loop,&loop));
        loop.mode=i;
        assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_FAULT &&
               c.phase==PAL_PM_CLIENT_FAULT && g.active==1 && vap_mapped);
        calls=loop.calls;
        assert(!pal_pm_client_window(&c) && !pal_pm_client_finish(&c,1) &&
               pal_pm_client_begin(&c)==PAL_PM_BEGIN_FAULT && loop.calls==calls);
        assert(!rg_video_producer_drain(&g));
    }
    pm_setup(&loop,&g,mapping,&c,0);
    assert(pal_pm_client_bind(&c,pm_loop,&loop));
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_GRANTED);
    token=c.token; calls=loop.calls;
    assert(!pal_pm_client_finish(&c,0) && c.phase==PAL_PM_CLIENT_FAULT &&
           c.token==token && g.active==token && loop.calls==calls &&
           !pal_pm_client_window(&c) && vap_mapped);
    assert(!rg_video_producer_drain(&g));
    for(i=1;i<=4;++i) {
        pm_setup(&loop,&g,mapping,&c,0);
        assert(pal_pm_client_bind(&c,pm_loop,&loop));
        assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_GRANTED);
        token=c.token; loop.mode=i;
        assert(!pal_pm_client_finish(&c,1) && c.phase==PAL_PM_CLIENT_FAULT &&
               c.token==token && !g.active);
        pm_closed(&loop); calls=loop.calls;
        assert(!pal_pm_client_finish(&c,1) && loop.calls==calls);
    }
    pm_setup(&loop,&g,mapping,&c,0);
    assert(pal_pm_client_bind(&c,pm_loop,&loop));
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_GRANTED);
    loop.proof=0;
    assert(!pal_pm_client_finish(&c,1) && g.active==c.token &&
           c.phase==PAL_PM_CLIENT_FAULT && vap_mapped);
    assert(!rg_video_producer_drain(&g));
    /* Actual end proof refusal cannot retire the producer or revoke
     * while hardware work may still be ongoing. */
    pm_setup(&loop,&g,mapping,&c,0);
    assert(pal_pm_client_bind(&c,pm_loop,&loop));
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_GRANTED);
    loop.complete=0;
    assert(!pal_pm_client_finish(&c,1) && g.active==c.token &&
           g.phase==RG_PRODUCER_FAULT && loop.interval.phase==PAL_INTERVAL_FAULT &&
           vap_mapped && vap_sets==1);
    /* Partial map failure and partial revoke: explicit containment
     * before producer fault, fatal reply, no token after failed ENTER. */
    pm_setup(&loop,&g,mapping,&c,0);
    assert(pal_pm_client_bind(&c,pm_loop,&loop));
    vap_mapfail=1;
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_FAULT &&
           !g.active && !pal_pm_client_window(&c) && loop.interval.phase==PAL_INTERVAL_FAULT &&
           loop.interval.aperture_result==PAL_VAP_GRANT &&
           loop.interval.contain_result==PAL_VAP_CONTAINED && !vap_mapped);
    pm_setup(&loop,&g,mapping,&c,0);
    assert(pal_pm_client_bind(&c,pm_loop,&loop));
    vap_maploss=1;
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_FAULT &&
           !g.active && loop.interval.contain_result==PAL_VAP_SCOPE &&
           loop.aperture.raw_may_be_mapped && vap_mapped);
    pm_setup(&loop,&g,mapping,&c,0);
    assert(pal_pm_client_bind(&c,pm_loop,&loop));
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_GRANTED);
    fence_badlow=1;
    assert(!pal_pm_client_finish(&c,1) && !g.active &&
           loop.interval.phase==PAL_INTERVAL_FAULT && !pal_pm_client_window(&c));
    /* Terminal token exhaustion precedes the physical map operation. */
    pm_setup(&loop,&g,mapping,&c,0);
    assert(pal_pm_client_bind(&c,pm_loop,&loop)); g.last_token=0xffffffffUL;
    assert(pal_pm_client_begin(&c)==PAL_PM_BEGIN_FAULT &&
           !vap_maps && !g.active && loop.interval.phase==PAL_INTERVAL_FAULT);
    vap_mode=0; fence_reset();
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    puts("PASS: PM v2 rendering interval: private selector/token only on grant, drained idle, complete/revoke before reply, uncertain transport and terminal containment");
}
/* Simulated real focus/event delivery, actual registry/map/producer
 * and native V86 fence policy. The scheduler and PM route proof are
 * mocks, not physical VMM state. */
typedef struct SwitchTest {
    RG_VideoVmRegistry registry;
    RG_VideoVm vm[2];
    RG_VideoMap map;
    RG_VideoProducer producer;
    RG_VideoTransition transition;
    PAL_Win31VddSwitch sw;
    PAL_PmClient client;
    PmLoop pm;
    unsigned setup,scope_ok,route_ok,fences,arms,route_checks;
    unsigned event_scope,schedule_fail,inline_event;
    unsigned schedules,cancels;
    unsigned long outstanding,ticket,last_cancel;
} SwitchTest;
static SwitchTest *switch_mock;
PAL_Win31VddSwitch pal_vdd_switch_context={0}; /* test-only unresolved native context */
unsigned long PAL_LIFE_CALL pal_vdd_os_schedule_switch(unsigned long ticket)
{
    SwitchTest *s=switch_mock;
    assert(s && !s->outstanding && ticket && s->sw.busy);
    assert(s->transition.phase==RG_TRANS_READY && !s->producer.active &&
           pal_win31_vdd_interval_idle(&s->pm.interval) && !vap_mapped);
    ++s->schedules; s->ticket=ticket;
    if(s->schedule_fail) return 0;
    if(s->inline_event) {
        assert(!pal_win31_vdd_switch_event(&s->sw,100,ticket));
        return 0; /* abnormal synchronous service behavior */
    }
    s->outstanding=0xabc00000UL+s->schedules;
    return s->outstanding;
}
void PAL_LIFE_CALL pal_vdd_os_cancel_switch(unsigned long handle)
{
    SwitchTest *s=switch_mock;
    assert(s && handle && handle==s->outstanding && !s->sw.handle);
    ++s->cancels; s->last_cancel=handle; s->outstanding=0;
}
static int switch_scope(void *cookie,PAL_VddSwitchOrigin why,
                        unsigned long vm,const PAL_VddControlFrame *f)
{
    SwitchTest *s=(SwitchTest *)cookie;
    assert(s==switch_mock && vm==100);
    assert((why==PAL_SWITCH_FOCUS)==(f!=0));
    if(f) assert(f->eax==PAL_VM_SET_DEVICE_FOCUS);
    return s->scope_ok && (why!=PAL_SWITCH_EVENT || s->event_scope);
}
static int switch_routes(void *cookie,const RG_VideoVmRef *ref)
{
    SwitchTest *s=(SwitchTest *)cookie;
    assert(s==switch_mock && s->sw.busy && s->sw.event_vm==100);
    assert(rg_video_map_ready(&s->map));
    assert(rg_video_producer_drained(&s->producer,&s->registry));
    assert(pal_win31_vdd_interval_idle(&s->pm.interval) && !vap_mapped);
    if(ref) assert(rg_video_map_physical(&s->map,*ref));
    else assert(!s->registry.owner->current);
    ++s->route_checks;
    return s->route_ok!=0;
}
static int switch_fence(void *cookie)
{
    SwitchTest *s=(SwitchTest *)cookie;
    PAL_VddFenceReport report;
    assert(!rg_video_map_ready(&s->map));
    if(s->setup) return 1;
    assert(s->event_scope);
    ++s->fences;
    fence_reset();
    assert(pal_win31_vdd_aperture_fence(&s->pm.aperture,&report)==PAL_VAP_OK);
    assert(report.expected==2 && report.low_verified && report.verified==2);
    return 1; /* test also models the separately qualified PM closure */
}
static int switch_arm(void *cookie,const RG_VideoVmRef *ref)
{
    SwitchTest *s=(SwitchTest *)cookie;
    assert(!rg_video_map_ready(&s->map));
    if(ref) assert(rg_video_vm_physical(&s->registry,*ref));
    if(!s->setup) ++s->arms;
    return 1;
}
static const RG_VideoMapOps switch_map_ops={switch_fence,switch_arm};
static void switch_setup(SwitchTest *s,unsigned pages,int et)
{
    unsigned i;
    context_setup_policy(pages,et,1);
    memset(s,0,sizeof(*s));
    switch_mock=s; s->setup=s->scope_ok=s->route_ok=s->event_scope=1;
    entry_init(et);
    assert(rg_video_vm_init(&s->registry,&owner)==RG_VIDEO_OK);
    for(i=0;i<2u;++i) {
        assert(rg_video_detach(&clients[i].slot)==RG_VIDEO_OK);
        assert(rg_video_vm_create(&s->registry,&s->vm[i],&clients[i].slot,
                                  &clients[i],100UL+i,i==0)==RG_VIDEO_OK);
        assert(rg_video_vm_publish(&s->registry,s->vm[i].ref,1)==RG_VIDEO_OK);
        assert(rg_video_vm_ready(&s->registry,s->vm[i].ref)==RG_VIDEO_OK);
    }
    assert(rg_video_map_init(&s->map,&s->registry,&switch_map_ops,s)==RG_MAP_OK);
    assert(rg_video_map_select(&s->map,&s->vm[0].ref)==RG_MAP_OK);
    pm_setup(&s->pm,&s->producer,&s->map,&s->client,&s->transition);
    s->sw.control=&pal_vdd_control_context; s->sw.transition=&s->transition;
    s->sw.interval=&s->pm.interval;
    s->sw.scope=switch_scope; s->sw.routes=switch_routes; s->sw.cookie=s;
    s->pm.server.switcher=&s->sw;
    assert(pal_pm_client_bind(&s->client,pm_loop,&s->pm));
    s->setup=0;
}
static PAL_VddSwitchResult switch_focus(SwitchTest *s,unsigned long vm,unsigned long device)
{
    PAL_VddControlFrame f;
    memset(&f,0,sizeof(f)); f.eax=PAL_VM_SET_DEVICE_FOCUS; f.ebx=vm; f.edx=device;
    return pal_win31_vdd_switch_focus(&s->sw,&f);
}
static int switch_deliver(SwitchTest *s)
{
    unsigned long ticket=s->ticket;
    assert(s->outstanding==s->sw.handle && s->outstanding);
    s->outstanding=0; /* VMM consumes handle before callback */
    return pal_win31_vdd_switch_event(&s->sw,100,ticket);
}
static void switch_tests(unsigned pages,int et)
{
    SwitchTest s;
    RG_VideoVmRef stale;
    unsigned long prior,ticket,token,handle;
    switch_setup(&s,pages,et);
    prior=m.io_count;
    assert(switch_focus(&s,101,2)==PAL_SWITCH_IGNORED && !s.schedules);
    assert(pal_pm_client_begin(&s.client)==PAL_PM_BEGIN_GRANTED);
    token=s.producer.active;
    assert(switch_focus(&s,101,PAL_VDD_DEVICE_ID)==PAL_SWITCH_ACCEPTED);
    assert(s.transition.phase==RG_TRANS_DRAIN && !s.outstanding &&
           s.producer.active==token && s.producer.phase==RG_PRODUCER_DRAINING);
    assert(m.io_count==prior && !s.fences && !s.arms && !s.schedules);
    /* Coalesce while outstanding, no event/poll-loop. Then leave
     * schedules but performs no hardware until actual callback. */
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && !s.schedules);
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED && !s.schedules);
    assert(pal_pm_client_finish(&s.client,1));
    assert(s.schedules==1 && s.outstanding && s.transition.phase==RG_TRANS_READY &&
           m.io_count==prior && !s.fences);
    ticket=s.ticket; handle=s.outstanding;
    assert(pal_pm_client_begin(&s.client)==PAL_PM_BEGIN_DEFER);
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED &&
           s.schedules==1 && s.sw.handle==handle && s.ticket==ticket);
    assert(pal_win31_vdd_switch_event(&s.sw,100,ticket+1) && s.sw.handle==handle);
    assert(switch_deliver(&s));
    assert(s.fences==1 && s.arms==1 && s.route_checks==1 && !s.sw.handle);
    assert(rg_video_map_physical(&s.map,s.vm[1].ref) &&
           rg_video_producer_drained(&s.producer,&s.registry));
    s.event_scope=0;
    assert(pal_win31_vdd_switch_event(&s.sw,100,ticket) && s.fences==1);
    s.event_scope=1;
    assert(pal_pm_client_begin(&s.client)==PAL_PM_BEGIN_DEFER);
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && s.schedules==2);
    assert(switch_deliver(&s));
    assert(s.fences==2 && s.arms==2 && s.route_checks==2 &&
           rg_video_map_physical(&s.map,s.vm[0].ref) && s.producer.phase==RG_PRODUCER_DRAINED &&
           !vap_mapped && pal_win31_vdd_interval_idle(&s.pm.interval));
    assert(pal_pm_client_begin(&s.client)==PAL_PM_BEGIN_GRANTED);
    assert(pal_pm_client_finish(&s.client,1) && s.schedules==2);
    /* Same-target event qualifies routes but leaves admission drained. */
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED);
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && s.schedules==3);
    assert(switch_deliver(&s) && s.fences==2 && s.route_checks==3 &&
           s.producer.phase==RG_PRODUCER_DRAINED);
    /* Cancel exactly the outstanding native handle, never consumed one. */
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED);
    ticket=s.ticket; handle=s.outstanding;
    assert(pal_win31_vdd_switch_close(&s.sw) && s.cancels==1 &&
           s.last_cancel==handle && s.transition.phase==RG_TRANS_CLOSED);
    assert(pal_win31_vdd_switch_close(&s.sw) && s.cancels==1);
    assert(pal_win31_vdd_switch_event(&s.sw,100,ticket) && s.fences==2);

    /* Independent simulated sessions, not recovery of live contexts. */
    switch_setup(&s,pages,et); prior=m.io_count;
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED);
    s.event_scope=0;
    assert(!switch_deliver(&s) && m.io_count==prior && !s.fences &&
           !s.sw.handle && s.sw.failed);
    assert(switch_focus(&s,100,0)==PAL_SWITCH_FATAL);
    assert(pal_win31_vdd_switch_close(&s.sw) && !s.cancels);
    switch_setup(&s,pages,et); prior=m.io_count;
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED);
    s.route_ok=0;
    assert(!switch_deliver(&s) && s.transition.phase==RG_TRANS_FAULT &&
           s.producer.phase==RG_PRODUCER_FAULT && s.fences==1 &&
           !s.sw.handle);
    assert(pal_win31_vdd_switch_close(&s.sw) && !s.cancels);
    switch_setup(&s,pages,et); prior=m.io_count;
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED);
    stale=s.vm[1].ref;
    /* Actual lifecycle stop under the mock qualified scope retires
     * target before event; exact queued generation must not grant. */
    assert(rg_video_map_stop(&s.map,stale)==RG_MAP_OK);
    assert(rg_video_vm_destroy(&s.registry,stale)==RG_VIDEO_OK);
    prior=m.io_count;
    assert(!switch_deliver(&s) && m.io_count==prior && s.fences==1 &&
           s.transition.phase==RG_TRANS_FAULT);
    switch_setup(&s,pages,et); prior=m.io_count;
    s.schedule_fail=1;
    assert(pal_pm_client_begin(&s.client)==PAL_PM_BEGIN_GRANTED);
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED);
    assert(!pal_pm_client_finish(&s.client,1) && s.schedules==1 &&
           s.producer.phase==RG_PRODUCER_FAULT && !s.producer.active &&
           s.transition.phase==RG_TRANS_FAULT && !s.fences && m.io_count==prior);
    switch_setup(&s,pages,et); prior=m.io_count;
    assert(pal_pm_client_begin(&s.client)==PAL_PM_BEGIN_GRANTED);
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED);
    assert(!pal_win31_vdd_switch_close(&s.sw)); /* not a completed interval */
    fence_badlow=1; /* actual revoke readback fails before scheduling */
    assert(!pal_pm_client_finish(&s.client,1) && !s.schedules &&
           !s.outstanding && !s.fences && m.io_count==prior &&
           s.pm.interval.phase==PAL_INTERVAL_FAULT && s.transition.phase==RG_TRANS_FAULT);
    switch_setup(&s,pages,et); prior=m.io_count;
    /* Unexpected delivery with pending ticket but in-progress interval:
     * even drained producer scalar cannot allow transition. Simulated
     * impossible reentry, no real VMM guarantee asserted. */
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED);
    s.pm.interval.phase=PAL_INTERVAL_ENDING;
    assert(!switch_deliver(&s) && !s.fences && !s.sw.handle &&
           s.pm.interval.phase==PAL_INTERVAL_FAULT && m.io_count==prior);
    switch_setup(&s,pages,et); prior=m.io_count;
    s.inline_event=1;
    assert(switch_focus(&s,101,0)==PAL_SWITCH_FATAL && !s.fences &&
           s.transition.phase==RG_TRANS_FAULT && m.io_count==prior);
    switch_setup(&s,pages,et); prior=m.io_count;
    assert(switch_focus(&s,999,0)==PAL_SWITCH_FATAL && !s.schedules &&
           s.transition.phase==RG_TRANS_FAULT && m.io_count==prior);
    switch_setup(&s,pages,et); prior=m.io_count;
    s.sw.ticket=0xffffffffUL;
    assert(switch_focus(&s,101,0)==PAL_SWITCH_FATAL && !s.schedules &&
           s.transition.phase==RG_TRANS_FAULT && m.io_count==prior);
    switch_mock=0; vap_mode=0; fence_reset();
    puts("PASS: deferred VDD selection: PM leave schedules once, focus coalesces, real model fence/capture/restore, reverse grant, stale target/ticket, cancel and terminal failures");
}
static void win31_io_dispatch(unsigned pages,int et)
{
    RG_VideoVmRegistry registry;
    RG_VideoMap mapping={0};
    RG_VideoVm entry[2];
    RG_VideoVmRef a,b,stale;
    PAL_VgaGuestVm vm[2];
    PAL_VgaTimingProfile shape={100u,80u,449u,400u,412u,414u};
    PAL_VgaContextImage prior;
    IoLookup map;
    unsigned i,calls;
    unsigned long kind,ports,reads,writes,reg=0x89abcdefUL;
    rg_u8 old_index;
    context_setup_policy(pages,et,1);
    memset(&registry,0,sizeof(registry)); memset(entry,0,sizeof(entry));
    memset(&map,0,sizeof(map));
    assert(rg_video_vm_init(&registry,&owner)==RG_VIDEO_OK);
    for(i=0;i<2u;++i) {
        assert(rg_video_detach(&clients[i].slot)==RG_VIDEO_OK);
        assert(rg_video_vm_create(&registry,&entry[i],&clients[i].slot,
                                  &clients[i],100UL+i,i==0)==RG_VIDEO_OK);
        assert(bind_guest(&vm[i],i,et));
        assert(rg_video_vm_publish(&registry,entry[i].ref,1)==RG_VIDEO_OK);
        if(i==0) assert(rg_video_vm_ready(&registry,entry[i].ref)==RG_VIDEO_OK);
    }
    assert(rg_video_map_init(&mapping,&registry,&test_map_ops,&mapping)==RG_MAP_OK);
    a=entry[0].ref; b=entry[1].ref;
    map.selected.ref=b; map.selected.guest=&vm[1];
    assert(rg_video_map_select(&mapping,&a)==RG_MAP_OK);
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    io_event(&mapping,&map,101,4,0x3c8,reg,PAL_WIN31_IO_DENIED,reg);
    assert(!map.calls);
    assert(rg_video_vm_ready(&registry,b)==RG_VIDEO_OK);
    entry_io_tests(&mapping,&map,et);
    entry_fence_tests(&mapping,et);
    entry_owner_route_tests(&mapping,et);
    entry_aperture_tests(&mapping,et);
    entry_pm_tests(&mapping,et);
    memcpy(&prior,&clients[1].image,sizeof(prior));
    /* Exact IOType comparison: every other low-word value, including
     * reserved, string and width combinations, is entirely unconsumed. */
    for(kind=0;kind<65536UL;++kind)
        if(kind!=0 && kind!=4 && kind!=12)
            io_event(&mapping,&map,101,kind,0x3c8,reg,PAL_WIN31_IO_UNSUPPORTED,reg);
    io_event(&mapping,&map,101,0x10000UL,0x3c8,reg,PAL_WIN31_IO_UNSUPPORTED,reg);
    io_event(&mapping,&map,101,0xffff0004UL,0x3c8,reg,PAL_WIN31_IO_UNSUPPORTED,reg);
    io_event(&mapping,&map,101,0x8000000cUL,0x3c8,reg,PAL_WIN31_IO_UNSUPPORTED,reg);
    io_event(&mapping,&map,101,12,65535UL,reg,PAL_WIN31_IO_UNSUPPORTED,reg);
    io_event(&mapping,&map,101,4,65536UL,reg,PAL_WIN31_IO_BAD_FRAME,reg);
    io_event(&mapping,&map,0,4,0x3c8,reg,PAL_WIN31_IO_BAD_FRAME,reg);
#if ULONG_MAX > 0xffffffffUL
    io_event(&mapping,&map,101,4,0x3c8,0xffffffffUL+1UL,
             PAL_WIN31_IO_BAD_FRAME,0xffffffffUL+1UL);
#endif
    io_event(&mapping,&map,999,4,0x3c8,reg,PAL_WIN31_IO_DENIED,reg);
    io_event(&mapping,&map,100,4,0x3c8,reg,PAL_WIN31_IO_NEEDS_PHYSICAL,reg);
    assert(!map.calls);
    assert(!memcmp(&prior,&clients[1].image,sizeof(prior)));
    map.absent=1;
    io_event(&mapping,&map,101,4,0x3c8,reg,PAL_WIN31_IO_DENIED,reg);
    map.absent=0; map.selected.ref=a;
    io_event(&mapping,&map,101,4,0x3c8,reg,PAL_WIN31_IO_DENIED,reg);
    map.selected.ref=b; map.selected.guest=&vm[0];
    io_event(&mapping,&map,101,4,0x3c8,reg,PAL_WIN31_IO_DENIED,reg);
    map.selected.guest=&vm[1];
    assert(!memcmp(&prior,&clients[1].image,sizeof(prior)));
    /* Upper accumulator bits ignored on OUT, retained on IN. Atomic
     * word writes go straight to VGA's indexed operation (not split). */
    io_event(&mapping,&map,101,12,0x3ce,0xfedc0204UL,PAL_WIN31_IO_HANDLED,0xfedc0204UL);
    assert(clients[1].image.regs.gc_index==4u && (clients[1].image.regs.gc[4]&3u)==2u);
    io_event(&mapping,&map,101,0,0x3ce,reg,PAL_WIN31_IO_HANDLED,0x89abcd04UL);
    old_index=clients[1].image.regs.seq_index;
    io_event(&mapping,&map,101,12,0x3c4,0x12340000UL,PAL_WIN31_IO_UNSUPPORTED,0x12340000UL);
    assert(clients[1].image.regs.seq_index==old_index);
    io_event(&mapping,&map,101,12,0x3c8,reg,PAL_WIN31_IO_UNSUPPORTED,reg);
    io_event(&mapping,&map,101,4,0x3bf,reg,PAL_WIN31_IO_UNSUPPORTED,reg);
    if(et) {
        io_event(&mapping,&map,101,4,0x3cd,0xa1230000UL,PAL_WIN31_IO_HANDLED,0xa1230000UL);
        io_event(&mapping,&map,101,0,0x3cd,reg,PAL_WIN31_IO_HANDLED,0x89abcd00UL);
    } else io_event(&mapping,&map,101,4,0x3cd,reg,PAL_WIN31_IO_UNSUPPORTED,reg);
    io_event(&mapping,&map,101,0,0x3da,reg,PAL_WIN31_IO_UNSUPPORTED,reg);
    assert(pal_vga_guest_vm_rebase(&vm[1],&shape,0,1,1)==PAL_VGA_GUEST_OK);
    io_event(&mapping,&map,101,0,0x3da,reg,PAL_WIN31_IO_HANDLED,
             et?0x89abcd80UL:0x89abcd00UL);
    io_event(&mapping,&map,101,4,0x3c8,0xaabbcc7bUL,PAL_WIN31_IO_HANDLED,0xaabbcc7bUL);
    io_event(&mapping,&map,101,4,0x3c9,0xdead0016UL,PAL_WIN31_IO_HANDLED,0xdead0016UL);
    calls=map.calls;
    assert(rg_video_map_suspend(&mapping,b)==RG_MAP_OK);
    io_event(&mapping,&map,101,4,0x3c9,reg,PAL_WIN31_IO_DENIED,reg);
    assert(map.calls==calls);
    assert(rg_video_vm_resume(&registry,b)==RG_VIDEO_OK);
    io_event(&mapping,&map,101,4,0x3c9,0xdead0017UL,PAL_WIN31_IO_HANDLED,0xdead0017UL);
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    {
        rg_u8 byte=0x5a,expected;
        PAL_VgaLatchImage before;
        memcpy(&before,&clients[1].image.latches,sizeof(before));
        assert(pal_win31_page_fault(&mapping,101,0xa1)==PAL_WIN31_PAGE_NEEDS_DECODE);
        assert(pal_win31_page_fault(&mapping,100,0xbf)==PAL_WIN31_PAGE_NEEDS_PHYSICAL);
        assert(pal_win31_page_fault(&mapping,101,0xc0)==PAL_WIN31_PAGE_OUTSIDE);
        assert(pal_win31_page_fault(&mapping,101,0x100)==PAL_WIN31_PAGE_BAD_FRAME);
        assert(pal_win31_page_fault(&mapping,999,0xa0)==PAL_WIN31_PAGE_DENIED);
        assert(!memcmp(&before,&clients[1].image.latches,sizeof(before)));
        assert(pal_win31_page_byte(&mapping,io_lookup,&map,101,0xa0,0xa1237UL,1,0,&byte)==PAL_WIN31_PAGE_BAD_FRAME);
        assert(pal_win31_page_byte(&mapping,io_lookup,&map,101,0xa1,0xa1237UL,2,0,&byte)==PAL_WIN31_PAGE_UNSUPPORTED);
        assert(byte==0x5a && !memcmp(&before,&clients[1].image.latches,sizeof(before)));
        expected=clients[1].bytes[3UL*pages*BANK_SIZE+(et?0x48dUL:0x1234UL)];
        assert(pal_win31_page_byte(&mapping,io_lookup,&map,101,0xa1,0xa1237UL,1,0,&byte)==PAL_WIN31_PAGE_HANDLED);
        assert(byte==expected);
        memcpy(&before,&clients[1].image.latches,sizeof(before));
        /* Qualify ordinary replace using the shared indexed port path. */
        io_event(&mapping,&map,101,12,0x3ce,0x0001UL,PAL_WIN31_IO_HANDLED,0x0001UL);
        io_event(&mapping,&map,101,12,0x3ce,0x0003UL,PAL_WIN31_IO_HANDLED,0x0003UL);
        io_event(&mapping,&map,101,12,0x3ce,0xff08UL,PAL_WIN31_IO_HANDLED,0xff08UL);
        io_event(&mapping,&map,101,12,0x3c4,0x0f02UL,PAL_WIN31_IO_HANDLED,0x0f02UL);
        byte=0xd3;
        assert(pal_win31_page_byte(&mapping,io_lookup,&map,101,0xa1,0xa1237UL,1,1,&byte)==PAL_WIN31_PAGE_HANDLED);
        assert(byte==0xd3 && clients[1].bytes[3UL*pages*BANK_SIZE+(et?0x48dUL:0x1234UL)]==0xd3);
        assert(!memcmp(&before,&clients[1].image.latches,sizeof(before)));
        assert(pal_win31_page_byte(&mapping,io_lookup,&map,100,0xa1,0xa1237UL,1,0,&byte)==PAL_WIN31_PAGE_NEEDS_PHYSICAL);
        assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    }
    assert(rg_video_map_select(&mapping,&b)==RG_MAP_OK);
    assert(m.dac_pos==123u*3u+2u);
    entry_guest_owner_page_test(&mapping,et);
    assert(m.plane[3][et?0x48dUL:0x1234UL]==0xd3);
    io_event(&mapping,&map,101,4,0x3c9,reg,PAL_WIN31_IO_NEEDS_PHYSICAL,reg);
    /* Explicit qualified foreground action occurs in test harness,
     * NOT in the adapter. Private DAC prefix survives actual restore. */
    guest_out(&live_access,0x3c9u,24);
    assert(m.dac[123*3]==22 && m.dac[123*3+1]==23 && m.dac[123*3+2]==24);
    assert(rg_video_map_stop(&mapping,b)==RG_MAP_OK);
    io_event(&mapping,&map,101,0,0x3c8,reg,PAL_WIN31_IO_DENIED,reg);
    assert(rg_video_vm_view(&registry,b));
    pal_vga_guest_vm_unbind(&vm[1]); stale=b;
    assert(rg_video_vm_destroy(&registry,b)==RG_VIDEO_OK);
    io_event(&mapping,&map,101,0,0x3c8,reg,PAL_WIN31_IO_DENIED,reg);
    assert(rg_video_vm_create(&registry,&entry[1],&clients[1].slot,&clients[1],101,0)==RG_VIDEO_OK);
    b=entry[1].ref;
    assert(bind_guest(&vm[1],1,et));
    assert(rg_video_vm_publish(&registry,b,1)==RG_VIDEO_OK);
    assert(rg_video_vm_ready(&registry,b)==RG_VIDEO_OK);
    assert(map.selected.ref.generation==stale.generation);
    io_event(&mapping,&map,101,0,0x3ce,reg,PAL_WIN31_IO_DENIED,reg);
    map.selected.ref=b;
    io_event(&mapping,&map,101,0,0x3ce,reg,PAL_WIN31_IO_HANDLED,0x89abcd08UL);
    /* Fresh binding is legitimate but deliberately damaged image
     * must be revoked, not interpreted as an ordinary refusal. */
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    if(et) {
        rg_u8 byte=0x7a;
        clients[1].fail_read=1;
        assert(pal_win31_page_byte(&mapping,io_lookup,&map,101,0xa1,0xa1237UL,1,0,&byte)==PAL_WIN31_PAGE_IMAGE_FAULT);
        assert(byte==0x7a);
    } else {
        clients[1].image.valid=0;
        io_event(&mapping,&map,101,0,0x3ce,reg,PAL_WIN31_IO_IMAGE_FAULT,reg);
    }
    assert(!rg_video_vm_guest(&registry,b) && !rg_video_vm_view(&registry,b));
    io_event(&mapping,&map,101,0,0x3ce,reg,PAL_WIN31_IO_DENIED,reg);
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    assert(rg_video_map_stop(&mapping,b)==RG_MAP_OK);
    pal_vga_guest_vm_unbind(&vm[1]);
    assert(rg_video_vm_destroy(&registry,b)==RG_VIDEO_OK);
    assert(rg_video_map_stop(&mapping,a)==RG_MAP_OK);
    pal_vga_guest_vm_unbind(&vm[0]);
    assert(rg_video_vm_destroy(&registry,a)==RG_VIDEO_OK);
}

/* The source fixture is a complete actual capture from the hardware
 * model, including a partial AC/DAC transaction, not synthetic flags.
 * Exercise the storage API through independent callback-backed leases. */
typedef struct SeedLease {
    rg_u8 bytes[MAX_VRAM];
    RG_VideoStore *lease;
    rg_offset capacity;
    unsigned bad_read, bad_write, alias;
} SeedLease;
static SeedLease seed_lease[2];
static PAL_VgaVmStorage seed_vm[2];
static ET4K_ExtRegisters seed_ext[2];

static int seed_read(void *cookie,rg_offset off,rg_u8 *p,unsigned n)
{
    SeedLease *a=cookie;
    assert(a->lease && n && off+n<=a->capacity);
    if(a->bad_read && off>=BANK_SIZE) return 0;
    while(n--) {
        *p++=a->bytes[a->alias?off%BANK_SIZE:off]; ++off;
    }
    return 1;
}
static int seed_write(void *cookie,rg_offset off,const rg_u8 *p,unsigned n)
{
    SeedLease *a=cookie;
    assert(a->lease && n && off+n<=a->capacity);
    if(a->bad_write && off>=BANK_SIZE) return 0;
    while(n--) {
        a->bytes[a->alias?off%BANK_SIZE:off]=*p++; ++off;
    }
    return 1;
}
static int seed_acquire(void *cookie,rg_offset n,RG_VideoStore *s)
{
    SeedLease *a=cookie;
    assert(!a->lease && n<=MAX_VRAM);
    a->lease=s; a->capacity=n;
    s->cookie=a; s->capacity=n; s->read=seed_read; s->write=seed_write;
    return 1;
}
static int seed_release(void *cookie,RG_VideoStore *s)
{
    SeedLease *a=cookie;
    assert(a->lease==s);
    a->lease=0; return 1;
}
static int seed_capture(void *cookie,void *storage)
{
    assert(cookie==&m && owner.phase==RG_VIDEO_SWITCHING);
    return pal_vga_context_capture(binding,storage,&live_access,&live_scratch,
                                   transfer_buf,sizeof(transfer_buf));
}
static int seed_restore(void *cookie,const void *storage)
{
    const PAL_VgaContextImage *i=storage;
    assert(cookie==&m && owner.phase==RG_VIDEO_SWITCHING);
    if(!pal_vga_context_restore(binding,i,&verification,&live_scratch,
                                transfer_buf,sizeof(transfer_buf))) return 0;
    live_access=i->access;
    return 1;
}
static const RG_VideoOps seed_ops={quiet,seed_capture,seed_restore,0};

static void check_seed(const PAL_VgaContextImage *a,const PAL_VgaContextImage *b)
{
    assert(a->valid && b->valid && a->binding==b->binding &&
           a->store!=b->store && a->scratch_address==b->scratch_address);
    /* All meaningful fields, including hidden access state and latches. */
    assert(!memcmp(&a->regs,&b->regs,sizeof(a->regs)));
    assert(!memcmp(&a->access,&b->access,sizeof(a->access)));
    assert(!memcmp(&a->latches,&b->latches,sizeof(a->latches)));
    if(a->extra) {
        assert(a->extra!=b->extra);
        assert(!memcmp(a->extra,b->extra,sizeof(ET4K_ExtRegisters)));
    } else assert(!b->extra);
}
static void seed_invalid(const PAL_VgaVmStorage *s,RG_VideoVmRegistry *r,RG_VideoVmRef ref)
{
    assert(!s->image.valid && !s->slot.saved && !s->guest.memory.slot);
    assert(!rg_video_vm_guest(r,ref) && !rg_video_vm_physical(r,ref));
    assert(rg_video_vm_ready(r,ref)==RG_VIDEO_NO_SNAPSHOT);
}

static void initial_seed(unsigned pages,int et)
{
    RG_VideoVmRegistry r;
    RG_VideoStoreAllocator alloc;
    PAL_VgaVmStorage *a=&seed_vm[0],*b=&seed_vm[1];
    RG_VideoVmRef ar,br,stale;
    const PAL_VgaContextImage *template_image=&clients[1].image;
    PAL_VgaSeedExtra extra=et?et4k_context_seed_extra:0;
    PAL_VgaContextImage bad;
    rg_offset cap=pages*PAL_VGA_MEMORY_BYTES,off;
    PAL_VgaCpuRoute route;
    unsigned long ports,reads,writes,value;
    unsigned i;
    rg_u8 actual,changed;
    context_setup_policy(pages,et,1);
    /* Model fixture was captured; detach its original test records.
     * The immutable template no longer participates in a registry. */
    assert(rg_video_detach(&clients[0].slot)==RG_VIDEO_OK);
    assert(rg_video_detach(&clients[1].slot)==RG_VIDEO_OK);
    memset(&owner,0,sizeof(owner)); memset(&r,0,sizeof(r));
    memset(seed_vm,0,sizeof(seed_vm)); memset(seed_ext,0,sizeof(seed_ext));
    memset(seed_lease,0,sizeof(seed_lease));
    assert(rg_video_owner_init(&owner,&seed_ops,&m)==RG_VIDEO_OK);
    assert(rg_video_vm_init(&r,&owner)==RG_VIDEO_OK);
    alloc.acquire=seed_acquire; alloc.release=seed_release;
    for(i=0;i<2u;++i) {
        alloc.cookie=&seed_lease[i];
        assert(pal_vga_vm_storage_create(&seed_vm[i],&r,binding,et?&seed_ext[i]:0,
                  &alloc,i+1u,i==0)==PAL_VGA_VM_STORAGE_OK);
    }
    ar=a->entry.ref; br=b->entry.ref; stale=ar; ++stale.generation;
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    assert(template_image->access.attr_data && template_image->access.dac_component==2);
    assert(pal_vga_vm_storage_seed_from_template(a,stale,template_image,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_INVALID);
    assert(pal_vga_vm_storage_seed_from_template(a,ar,template_image,extra,transfer_buf,1)
           ==PAL_VGA_VM_STORAGE_INVALID);
    bad=*template_image; bad.access.known=0;
    assert(pal_vga_vm_storage_seed_from_template(a,ar,&bad,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_INVALID);
    bad=*template_image; bad.store=&a->store;
    assert(pal_vga_vm_storage_seed_from_template(a,ar,&bad,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_INVALID);
    bad=*template_image; bad.binding=et?&base:&extended.base;
    assert(pal_vga_vm_storage_seed_from_template(a,ar,&bad,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_INVALID);
    if(et) {
        ET4K_ExtRegisters invalid=clients[1].extra;
        invalid.valid=0; bad=*template_image; bad.extra=&invalid;
        assert(pal_vga_vm_storage_seed_from_template(a,ar,template_image,0,transfer_buf,4095)
               ==PAL_VGA_VM_STORAGE_INVALID);
        assert(pal_vga_vm_storage_seed_from_template(a,ar,&bad,extra,transfer_buf,4095)
               ==PAL_VGA_VM_STORAGE_COPY_FAILED);
        assert(!seed_ext[0].valid);
    }
    /* Deliberately use a non-dividing buffer size. Real writes occur
     * before the injected middle fault; no partial image published. */
    clients[1].fail_read=1;
    assert(pal_vga_vm_storage_seed_from_template(a,ar,template_image,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_COPY_FAILED);
    clients[1].fail_read=0;
    seed_lease[0].bad_write=1;
    assert(pal_vga_vm_storage_seed_from_template(a,ar,template_image,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_COPY_FAILED);
    seed_invalid(a,&r,ar); seed_lease[0].bad_write=0;
    seed_lease[0].bad_read=1;
    assert(pal_vga_vm_storage_seed_from_template(a,ar,template_image,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_COPY_FAILED);
    seed_invalid(a,&r,ar); seed_lease[0].bad_read=0;
    seed_lease[0].alias=1;
    assert(pal_vga_vm_storage_seed_from_template(a,ar,template_image,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_COPY_FAILED);
    seed_invalid(a,&r,ar); seed_lease[0].alias=0;
    assert(pal_vga_vm_storage_seed_from_template(a,ar,template_image,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_OK);
    check_seed(template_image,&a->image);
    assert(!memcmp(clients[1].bytes,seed_lease[0].bytes,cap));
    assert(!a->slot.saved && !rg_video_vm_guest(&r,ar));
    assert(pal_vga_vm_storage_seed_from_template(a,ar,template_image,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_INVALID);
    assert(pal_vga_vm_storage_publish(a,ar)==PAL_VGA_VM_STORAGE_OK);
    assert(!rg_video_vm_guest(&r,ar));
    assert(pal_vga_vm_storage_seed_from_vm(b,br,a,ar,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_INVALID); /* still CREATING */
    assert(rg_video_vm_ready(&r,ar)==RG_VIDEO_OK);
    assert(pal_vga_vm_storage_seed_from_vm(b,br,a,stale,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_INVALID);
    assert(pal_vga_vm_storage_seed_from_template(b,br,&a->image,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_INVALID);
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes &&
           !owner.current);
    /* Explicit physical grant/restoration is a different operation.
     * Source may no longer be cloned while it owns physical video. */
    assert(rg_video_vm_select(&r,&ar)==RG_VIDEO_OK);
    assert(rg_video_vm_physical(&r,ar)==&a->slot);
    assert(pal_vga_vm_storage_seed_from_vm(b,br,a,ar,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_INVALID);
    assert(rg_video_vm_select(&r,0)==RG_VIDEO_OK);
    assert(a->slot.saved);
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    assert(pal_vga_vm_storage_seed_from_vm(b,br,a,ar,extra,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_OK);
    check_seed(&a->image,&b->image);
    assert(!memcmp(seed_lease[0].bytes,seed_lease[1].bytes,cap));
    assert(!b->slot.saved && !rg_video_vm_guest(&r,br));
    assert(pal_vga_vm_storage_publish(b,br)==PAL_VGA_VM_STORAGE_OK);
    assert(rg_video_vm_ready(&r,br)==RG_VIDEO_OK);
    assert(rg_video_vm_guest(&r,br)==&b->slot && !rg_video_vm_physical(&r,br));
    assert(et?et4k_guest_vm_bind(&b->guest,&b->slot,&b->image,&extended):
              pal_vga_guest_vm_bind_ibm(&b->guest,&b->slot,&b->image,&base));
    assert(pal_vga_guest_vm_in(&b->guest,0x3c6,1,&value)==PAL_VGA_GUEST_OK &&
           value==a->image.regs.pel_mask);
    if(et) {
        assert(pal_vga_guest_vm_out(&b->guest,0x3cd,1,0)==PAL_VGA_GUEST_OK);
        assert(seed_ext[1].bank==0 && seed_ext[0].bank!=0);
    }
    assert(pal_vga_guest_vm_read(&b->guest,0xa1237UL,&actual)==PAL_VGA_GUEST_OK);
    if(et) assert(et4k_memory_route(&b->image.regs,&seed_ext[1],cap,
                                  0xa1237UL,&route));
    else assert(pal_vga_memory_route(&b->image.regs,cap,0xa1237UL,
                                   PAL_VGA_LOCATION_CHAIN_ALIGNED,&route));
    off=(rg_offset)route.byte.read_plane*(cap/4UL)+route.byte.address;
    assert(actual==seed_lease[0].bytes[off]);
    changed=(rg_u8)(actual^0xffu);
    vm_reg_write(&b->guest,0x3ceu,1,0);
    vm_reg_write(&b->guest,0x3ceu,3,0);
    vm_reg_write(&b->guest,0x3ceu,8,255);
    vm_reg_write(&b->guest,0x3c4u,2,15);
    assert(pal_vga_guest_vm_write(&b->guest,0xa1237UL,changed)==PAL_VGA_GUEST_OK);
    assert(seed_lease[1].bytes[off]==changed && seed_lease[0].bytes[off]==actual);
    /* Source immutable after a successful clone and later dispatch. */
    assert(!memcmp(clients[1].bytes,seed_lease[0].bytes,cap));
    assert(!memcmp(&a->image.latches,&template_image->latches,sizeof(a->image.latches)));
    off=cap-1; changed=(rg_u8)(seed_lease[0].bytes[off]^0xffu);
    assert(b->store.write(b->store.cookie,off,&changed,1));
    assert(seed_lease[0].bytes[off]!=seed_lease[1].bytes[off]);
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    assert(rg_video_vm_stop(&r,br)==RG_VIDEO_OK);
    pal_vga_guest_vm_unbind(&b->guest);
    assert(pal_vga_vm_storage_destroy(b,br)==PAL_VGA_VM_STORAGE_OK);
    assert(rg_video_vm_stop(&r,ar)==RG_VIDEO_OK);
    assert(pal_vga_vm_storage_destroy(a,ar)==PAL_VGA_VM_STORAGE_OK);
    assert(!r.head && !seed_lease[0].lease && !seed_lease[1].lease);
}

/* A genuinely untracked startup: no prior context capture, no inferred
 * scratch contents and no known access shadow. The first grant must
 * reconstruct chosen normalized hidden state from captured real VRAM. */
typedef struct BootModel {
    RG_VideoMap map;
    RG_VideoVmRegistry registry;
    RG_VideoVmRef ref;
    rg_offset address;
    unsigned authorized,fenced,armed,captured,fail_arm;
    PAL_VgaTextSeed *text;
    PAL_VgaTextBios bios;
    void *text_extra;
    PAL_VgaSeedExtra text_copy;
} BootModel;
static int boot_authorize(void *cookie,RG_VideoVmRef ref)
{
    BootModel *b=cookie;
    assert(b->map.phase==RG_MAP_BUSY && !owner.current && !b->fenced);
    assert(ref.handle==b->ref.handle && ref.generation==b->ref.generation);
    return b->authorized!=0;
}
static int boot_fence(void *cookie)
{
    BootModel *b=cookie;
    assert(b->map.phase==RG_MAP_BUSY && b->authorized);
    assert(!rg_video_map_physical(&b->map,b->ref));
    b->fenced=1; b->armed=0; return 1;
}
static int boot_arm(void *cookie,const RG_VideoVmRef *ref)
{
    BootModel *b=cookie;
    assert(b->map.phase==RG_MAP_BUSY && b->fenced);
    assert(!rg_video_map_physical(&b->map,b->ref));
    if(ref) {
        const RG_VideoContext *slot=rg_video_vm_physical(&b->registry,*ref);
        const PAL_VgaContextImage *image;
        assert(b->captured==1 && slot);
        image=slot->storage;
        if(b->text && !b->text->valid)
            assert(b->text->pending && !pal_vga_text_seed_bios(b->text));
        assert(!m.ac_data && !m.dac_read && !m.dac_pos);
        assert(!memcmp(m.latch,image->latches.bytes,4));
        assert(live_scratch.known==15u && pal_vga_access_ready(&live_access));
    } else assert(!owner.current);
    if(b->fail_arm) return 0;
    b->armed=1; return 1;
}
static int boot_initial(void *cookie,void *storage)
{
    BootModel *b=cookie;
    PAL_VgaContextImage *i=storage;
    unsigned long writes=m.aperture_writes;
    unsigned p;
    int ok;
    assert(b->fenced && !b->armed && owner.phase==RG_VIDEO_SWITCHING);
    assert(i==&seed_vm[0].image && !i->valid);
    assert(!pal_vga_access_ready(&live_access) && !live_scratch.known);
    ok=pal_vga_context_capture_initial(binding,i,b->address,transfer_buf,sizeof(transfer_buf));
    assert(m.aperture_writes==writes);
    if(ok) {
        assert(i->valid && (m.seq[1]&32u));
        for(p=0;p<4u;++p) {
            assert(i->latches.bytes[p]==m.plane[p][b->address]);
            assert(!memcmp(seed_lease[0].bytes+p*(binding->capacity/4UL),
                           m.plane[p],binding->capacity/4UL));
        }
        if(b->text) {
            PAL_VgaTextBios bad=b->bios;
            RG_VideoVmRef stale=b->ref;
            unsigned long ports=m.io_count,reads=m.aperture_reads;
            bad.low[0]=0x13;
            ++stale.generation;
            assert(!pal_vga_text_seed_capture(b->text,&b->map,&seed_vm[0],stale,&b->bios,
                                             b->text_extra,b->text_copy));
            assert(!pal_vga_text_seed_capture(b->text,&b->map,&seed_vm[0],b->ref,&bad,
                                             b->text_extra,b->text_copy));
            assert(!b->text->pending && !b->text->valid);
            i->regs.seq[3]=1; /* alternate character map is not this policy */
            assert(!pal_vga_text_seed_capture(b->text,&b->map,&seed_vm[0],b->ref,&b->bios,
                                             b->text_extra,b->text_copy));
            i->regs.seq[3]=0;
            i->access.attr_data=1;
            assert(!pal_vga_text_seed_capture(b->text,&b->map,&seed_vm[0],b->ref,&b->bios,
                                             b->text_extra,b->text_copy));
            i->access.attr_data=0;
            seed_lease[0].bad_read=1;
            assert(!pal_vga_text_seed_capture(b->text,&b->map,&seed_vm[0],b->ref,&b->bios,
                                             b->text_extra,b->text_copy));
            seed_lease[0].bad_read=0;
            if(b->text_extra) {
                ET4K_ExtRegisters *x=i->extra;
                x->bank=1;
                assert(!pal_vga_text_seed_capture(b->text,&b->map,&seed_vm[0],b->ref,&b->bios,
                                                 b->text_extra,b->text_copy));
                x->bank=0;
            }
            assert(pal_vga_text_seed_capture(b->text,&b->map,&seed_vm[0],b->ref,&b->bios,
                                             b->text_extra,b->text_copy));
            assert(!pal_vga_text_seed_bios(b->text) && !b->text->valid);
            assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
        }
        ++b->captured;
    }
    return ok;
}
static const RG_VideoMapOps boot_map_ops={boot_fence,boot_arm};
static const RG_VideoBootOps boot_ops={boot_authorize,boot_initial};

static void system_bootstrap(unsigned pages,int et,int bad)
{
    BootModel b;
    RG_VideoStoreAllocator alloc;
    PAL_VgaVmStorage *s=&seed_vm[0];
    rg_offset size=pages*BANK_SIZE,k;
    rg_u8 old_latches[4],actual_latches[4],palette[768],clock,idx,bank;
    unsigned p;
    unsigned long ports,reads,writes;
    memset(&b,0,sizeof(b)); memset(&owner,0,sizeof(owner));
    memset(clients,0,sizeof(clients)); memset(&base,0,sizeof(base));
    memset(seed_vm,0,sizeof(seed_vm)); memset(seed_ext,0,sizeof(seed_ext));
    memset(seed_lease,0,sizeof(seed_lease));
    pal_vga_access_invalidate(&live_access);
    pal_vga_scratch_forget(&live_scratch);
    seed(1);
    m.buffered_dac=1;
    m.context_pages=pages; m.context_et=et!=0;
    m.crtc[0x36]=0x43; m.crtc[0x37]=0x0f;
    m.bank=et && pages>1u?0x23u:0;
    m.seq[4]=et?14u:2u; m.gc[5]=et?0x40u:0x10u;
    m.gc[6]=et?5u:14u;
    if(et) m.seq[1]|=32u;
    m.dac_read=0; m.dac_pos=766u; m.rgb[0]=11;
    b.address=size-17u;
    for(p=0;p<4u;++p) {
        for(k=0;k<size;++k) m.plane[p][k]=(rg_u8)(k*(p+3u)+(k>>8)+p*17u);
        actual_latches[p]=m.plane[p][b.address];
        old_latches[p]=m.latch[p]=(rg_u8)(actual_latches[p]^255u);
    }
    memcpy(palette,m.dac,sizeof(palette));
    clock=m.seq[1]; idx=m.attr_index; bank=m.bank;
    if(et) {
        assert(et4k_context_init(&extended,&context_io,pages*PAL_VGA_MEMORY_BYTES,&m,context_key));
        binding=&extended.base;
    } else {
        base.io=&context_io; base.capacity=PAL_VGA_MEMORY_BYTES; binding=&base;
    }
    assert(rg_video_owner_init(&owner,&seed_ops,&m)==RG_VIDEO_OK);
    assert(rg_video_vm_init(&b.registry,&owner)==RG_VIDEO_OK);
    alloc.cookie=&seed_lease[0]; alloc.acquire=seed_acquire; alloc.release=seed_release;
    assert(pal_vga_vm_storage_create(s,&b.registry,binding,et?&seed_ext[0]:0,
                                     &alloc,1UL,1)==PAL_VGA_VM_STORAGE_OK);
    b.ref=s->entry.ref;
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    assert(rg_video_map_bootstrap(&b.map,&b.registry,&boot_map_ops,&b,b.ref,&boot_ops,&b)
           ==RG_MAP_AUTHORITY_REFUSED);
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    assert(!pal_vga_context_capture_initial(binding,&s->image,size,transfer_buf,sizeof(transfer_buf)));
    assert(m.io_count==ports && !s->image.valid);
    b.authorized=1;
    seed_lease[0].bad_write=bad==1;
    seed_lease[0].alias=bad==2;
    seed_lease[0].bad_read=bad==3;
    if(bad) {
        assert(rg_video_map_bootstrap(&b.map,&b.registry,&boot_map_ops,&b,b.ref,&boot_ops,&b)
               ==RG_MAP_OWNER_FAILED);
        assert(b.map.last_owner_result==RG_VIDEO_CAPTURE_FAILED &&
               !s->image.valid && !s->image.regs.valid && !s->image.latches.valid &&
               !pal_vga_access_ready(&s->image.access) && !s->slot.saved);
        assert(!rg_video_map_physical(&b.map,b.ref) && !rg_video_map_guest(&b.map,b.ref));
        assert(!b.armed && b.fenced && m.aperture_writes==writes);
        return;
    }
    assert(rg_video_map_bootstrap(&b.map,&b.registry,&boot_map_ops,&b,b.ref,&boot_ops,&b)
           ==RG_MAP_OK);
    assert(b.armed && rg_video_map_physical(&b.map,b.ref) &&
           !rg_video_map_guest(&b.map,b.ref));
    check_live(&s->image.regs,0);
    assert(m.seq[1]==clock && m.attr_index==idx && m.bank==bank);
    assert(!memcmp(m.dac,palette,sizeof(palette)));
    assert(!memcmp(m.latch,actual_latches,4) && memcmp(m.latch,old_latches,4));
    assert(live_scratch.address==b.address && !memcmp(live_scratch.bytes,actual_latches,4));
    for(p=0;p<4u;++p)
        for(k=0;k<size;++k) assert(m.plane[p][k]==(rg_u8)(k*(p+3u)+(k>>8)+p*17u));
    ports=m.io_count;
    assert(!pal_vga_context_capture_initial(binding,&s->image,b.address,transfer_buf,sizeof(transfer_buf)));
    assert(m.io_count==ports);
    assert(rg_video_map_select(&b.map,0)==RG_MAP_OK);
    assert(rg_video_map_guest(&b.map,b.ref) && !rg_video_map_physical(&b.map,b.ref));
    assert(s->slot.snapshot_serial==2 && s->image.valid && !memcmp(s->image.latches.bytes,actual_latches,4));
    assert(rg_video_map_stop(&b.map,b.ref)==RG_MAP_OK);
    assert(pal_vga_vm_storage_destroy(s,b.ref)==PAL_VGA_VM_STORAGE_OK);
}

/* Test-only conventional text register and BIOS fixture. No production
 * table: the construction always derives the seed from real capture. */
static PAL_VgaTextSeed text_seed;
static ET4K_ExtRegisters text_ext;
static void text_fixture(BootModel *b,unsigned pages,int et)
{
    rg_offset size=pages*BANK_SIZE,k;
    unsigned p,g,h;
    seed(1);
    m.buffered_dac=1; m.context_pages=pages; m.context_et=et!=0;
    m.seq[1]=0; m.seq[2]=3; m.seq[3]=0; m.seq[4]=2;
    memset(m.gc,0,sizeof(m.gc)); m.gc[5]=0x10; m.gc[6]=0x0e; m.gc[8]=255;
    m.crtc[0]=0x5f; m.crtc[1]=0x4f; m.crtc[3]=0x82; m.crtc[5]=0x80;
    m.crtc[6]=0xbf; m.crtc[7]=0x1f; m.crtc[9]=0x4f;
    m.crtc[0x0a]=0x0d; m.crtc[0x0b]=0x0e;
    m.crtc[0x0c]=m.crtc[0x0d]=0; m.crtc[0x0e]=0; m.crtc[0x0f]=83;
    m.crtc[0x10]=0x9c; m.crtc[0x11]=0x8e; m.crtc[0x12]=0x8f;
    m.crtc[0x13]=40; m.crtc[0x17]=0xa3; m.crtc[0x18]=255;
    m.crtc[0x36]=0x43; m.crtc[0x37]=0x0f; m.bank=0;
    m.attr[0x10]&=0xfeu;
    /* Deliberately dirty ALL planes, including padding/inactive fonts. */
    for(p=0;p<4u;++p)
        for(k=0;k<size;++k) m.plane[p][k]=(rg_u8)(1u+(k+p*5u)%251u);
    for(g=0;g<256u;++g)
        for(h=0;h<16u;++h)
            m.plane[2][g*32u+h]=(rg_u8)(g==32u?0u:(g*17u+h*19u)&255u);
    b->bios.low[0]=3; b->bios.low[1]=80;
    b->bios.low[4]=16; /* page bytes = 4096 */
    b->bios.low[7]=3; b->bios.low[8]=1; /* source cursor row 1 col 3 */
    b->bios.low[9]=17; /* inactive page cursor */
    b->bios.low[0x60u-0x49u]=0x0e;
    b->bios.low[0x61u-0x49u]=0x0d;
    b->bios.low[0x63u-0x49u]=0xd4; b->bios.low[0x64u-0x49u]=3;
    b->bios.high[0]=24; b->bios.high[1]=16;
    b->bios.high[3]=0x60; /* other firmware video flags retained */
}
static void dos_text_seed(unsigned pages,int et,int fail_arm)
{
    BootModel b;
    RG_VideoStoreAllocator alloc;
    PAL_VgaVmStorage *s=&seed_vm[0],*d=&seed_vm[1];
    RG_VideoVmRef dr,stale;
    PAL_VgaTextBios observed,wrong;
    rg_offset size=pages*BANK_SIZE,row;
    rg_u8 value,expected,original;
    unsigned p,k;
    unsigned long ports,reads,writes;
    RG_VideoMapResult rc;
    memset(&b,0,sizeof(b)); memset(&owner,0,sizeof(owner));
    memset(clients,0,sizeof(clients)); memset(&base,0,sizeof(base));
    memset(seed_vm,0,sizeof(seed_vm)); memset(seed_ext,0,sizeof(seed_ext));
    memset(seed_lease,0,sizeof(seed_lease)); memset(&text_seed,0,sizeof(text_seed));
    memset(&text_ext,0,sizeof(text_ext));
    pal_vga_access_invalidate(&live_access); pal_vga_scratch_forget(&live_scratch);
    text_fixture(&b,pages,et);
    b.address=size-17u; b.authorized=1; b.text=&text_seed;
    b.text_extra=et?&text_ext:0; b.text_copy=et?et4k_context_seed_text_extra:0;
    if(et) {
        assert(et4k_context_init(&extended,&context_io,pages*PAL_VGA_MEMORY_BYTES,&m,context_key));
        binding=&extended.base;
    } else {
        base.io=&context_io; base.capacity=PAL_VGA_MEMORY_BYTES; binding=&base;
    }
    assert(rg_video_owner_init(&owner,&seed_ops,&m)==RG_VIDEO_OK);
    assert(rg_video_vm_init(&b.registry,&owner)==RG_VIDEO_OK);
    alloc.cookie=&seed_lease[0]; alloc.acquire=seed_acquire; alloc.release=seed_release;
    assert(pal_vga_vm_storage_create(s,&b.registry,binding,et?&seed_ext[0]:0,
                                     &alloc,1UL,1)==PAL_VGA_VM_STORAGE_OK);
    b.ref=s->entry.ref;
    assert(!pal_vga_text_seed_capture(&text_seed,&b.map,s,b.ref,&b.bios,b.text_extra,b.text_copy));
    b.fail_arm=fail_arm!=0;
    rc=rg_video_map_bootstrap(&b.map,&b.registry,&boot_map_ops,&b,b.ref,&boot_ops,&b);
    if(fail_arm) {
        assert(rc==RG_MAP_ARM_FAILED && b.map.phase==RG_MAP_FAULT);
        assert(text_seed.pending && !text_seed.valid && !pal_vga_text_seed_bios(&text_seed));
        assert(!pal_vga_text_seed_accept(&text_seed,&b.map,rc));
        assert(!text_seed.pending && !text_seed.valid);
        assert(!pal_vga_text_seed_accept(&text_seed,&b.map,RG_MAP_OK));
        b.fail_arm=0;
        assert(rg_video_map_recover(&b.map)==RG_MAP_OK);
        assert(!pal_vga_text_seed_bios(&text_seed));
        assert(rg_video_map_stop(&b.map,b.ref)==RG_MAP_OK);
        assert(pal_vga_vm_storage_destroy(s,b.ref)==PAL_VGA_VM_STORAGE_OK);
        return;
    }
    assert(rc==RG_MAP_OK);
    assert(!pal_vga_text_seed_bios(&text_seed));
    assert(pal_vga_text_seed_accept(&text_seed,&b.map,rc));
    assert(!pal_vga_text_seed_accept(&text_seed,&b.map,rc));
    assert(m.crtc[0x0f]==83 && s->image.regs.crtc[0x0f]==83);
    assert(text_seed.regs.crtc[0x0f]==0);
    observed=*pal_vga_text_seed_bios(&text_seed);
    for(k=0;k<30u;++k) assert(observed.low[k]==(k>=7u && k<23u?0:b.bios.low[k]));
    assert(!memcmp(observed.high,b.bios.high,7));
    assert(pal_vga_text_seed_bios_matches(&text_seed,&observed));
    assert(!pal_vga_text_seed_capture(&text_seed,&b.map,s,b.ref,&b.bios,b.text_extra,b.text_copy));
    /* System keeps its real hardware while the private guest is made. */
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    alloc.cookie=&seed_lease[1];
    assert(pal_vga_vm_storage_create(d,&b.registry,binding,et?&seed_ext[1]:0,
                                     &alloc,2UL,0)==PAL_VGA_VM_STORAGE_OK);
    dr=d->entry.ref; stale=dr; ++stale.generation;
    wrong=observed; wrong.low[7]=1;
    memset(seed_lease[1].bytes,0xcc,d->store.capacity);
    assert(pal_vga_vm_storage_seed_text(d,dr,&text_seed,&wrong,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_INVALID);
    assert(pal_vga_vm_storage_seed_text(d,stale,&text_seed,&observed,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_INVALID);
    assert(seed_lease[1].bytes[0]==0xccu && !d->image.valid);
    seed_lease[1].bad_write=1;
    assert(pal_vga_vm_storage_seed_text(d,dr,&text_seed,&observed,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_COPY_FAILED);
    seed_invalid(d,&b.registry,dr); seed_lease[1].bad_write=0;
    seed_lease[1].bad_read=1;
    assert(pal_vga_vm_storage_seed_text(d,dr,&text_seed,&observed,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_COPY_FAILED);
    seed_invalid(d,&b.registry,dr); seed_lease[1].bad_read=0;
    seed_lease[1].alias=1;
    assert(pal_vga_vm_storage_seed_text(d,dr,&text_seed,&observed,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_COPY_FAILED);
    seed_invalid(d,&b.registry,dr); seed_lease[1].alias=0;
    assert(pal_vga_vm_storage_seed_text(d,dr,&text_seed,&observed,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_OK);
    assert(!d->slot.saved && !rg_video_map_guest(&b.map,dr));
    for(p=0;p<4u;++p) for(row=0;row<size;++row) {
        expected=0;
        if(p<2u && row<32768UL && !(row&1UL) && row%4096UL<4000UL)
            expected=p==0?32u:7u;
        if(p==2u && row<8192UL && row%32UL<16UL && row/32UL!=32UL)
            expected=(rg_u8)((row/32UL*17UL+row%32UL*19UL)&255UL);
        assert(seed_lease[1].bytes[p*size+row]==expected);
    }
    assert(d->image.scratch_address==size-1UL &&
           d->image.latches.valid && !d->image.latches.bytes[0] &&
           !d->image.latches.bytes[1] && !d->image.latches.bytes[2] &&
           !d->image.latches.bytes[3]);
    assert(d->image.regs.crtc[0x0f]==0 && pal_vga_access_ready(&d->image.access));
    assert(pal_vga_vm_storage_publish(d,dr)==PAL_VGA_VM_STORAGE_OK);
    assert(!rg_video_map_guest(&b.map,dr));
    assert(rg_video_vm_ready(&b.registry,dr)==RG_VIDEO_OK);
    assert(rg_video_map_guest(&b.map,dr) && rg_video_map_physical(&b.map,b.ref));
    assert(et?et4k_guest_vm_bind(&d->guest,&d->slot,&d->image,&extended):
              pal_vga_guest_vm_bind_ibm(&d->guest,&d->slot,&d->image,&base));
    assert(pal_vga_guest_vm_read(&d->guest,0xb8000UL,&value)==PAL_VGA_GUEST_OK && value==32u);
    assert(pal_vga_guest_vm_read(&d->guest,0xb8001UL,&value)==PAL_VGA_GUEST_OK && value==7u);
    original=m.plane[0][0];
    assert(pal_vga_guest_vm_write(&d->guest,0xb8000UL,'X')==PAL_VGA_GUEST_OK);
    assert(pal_vga_guest_vm_read(&d->guest,0xb8000UL,&value)==PAL_VGA_GUEST_OK && value=='X');
    assert(seed_lease[1].bytes[0]=='X' && m.plane[0][0]==original &&
           seed_lease[0].bytes[0]==original);
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    /* Exercise real modeled replay of generated memory, then return
     * the preserved firmware-origin system contents unchanged. */
    assert(rg_video_map_select(&b.map,&dr)==RG_MAP_OK);
    assert(rg_video_map_physical(&b.map,dr) && m.plane[0][0]=='X' && !m.crtc[0x0f]);
    for(p=0;p<4u;++p) assert(!memcmp(m.plane[p],seed_lease[1].bytes+p*size,size));
    assert(rg_video_map_select(&b.map,&b.ref)==RG_MAP_OK);
    assert(rg_video_map_physical(&b.map,b.ref) && m.crtc[0x0f]==83);
    for(p=0;p<4u;++p) assert(!memcmp(m.plane[p],seed_lease[0].bytes+p*size,size));
    assert(rg_video_map_stop(&b.map,dr)==RG_MAP_OK);
    pal_vga_guest_vm_unbind(&d->guest);
    assert(pal_vga_vm_storage_destroy(d,dr)==PAL_VGA_VM_STORAGE_OK);
    /* Recycled handle gets a clean image, never the previous guest's X. */
    assert(pal_vga_vm_storage_create(d,&b.registry,binding,et?&seed_ext[1]:0,
                                     &alloc,2UL,0)==PAL_VGA_VM_STORAGE_OK);
    assert(d->entry.ref.generation!=dr.generation);
    assert(pal_vga_vm_storage_seed_text(d,dr,&text_seed,&observed,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_INVALID);
    dr=d->entry.ref;
    assert(pal_vga_vm_storage_seed_text(d,dr,&text_seed,&observed,transfer_buf,4095)
           ==PAL_VGA_VM_STORAGE_OK && seed_lease[1].bytes[0]==32u);
    assert(rg_video_map_stop(&b.map,dr)==RG_MAP_OK);
    assert(pal_vga_vm_storage_destroy(d,dr)==PAL_VGA_VM_STORAGE_OK);
    memset(&text_seed,0,sizeof(text_seed)); /* retire with registry */
    assert(rg_video_map_stop(&b.map,b.ref)==RG_MAP_OK);
    assert(pal_vga_vm_storage_destroy(s,b.ref)==PAL_VGA_VM_STORAGE_OK);
}

int main(void)
{
    registers();
    extensions();
    extension_bank_restore();
    vram();
    access_roundtrips();
    access_failures();
    context_roundtrip(1,0);
    puts("PASS: composite IBM VGA two-owner switch, scratch and hidden phases");
    context_roundtrip(1,1);
    context_roundtrip(2,1);
    context_roundtrip(4,1);
    puts("PASS: composite ET4000AX 256/512/1024KiB two-owner switch, KEY reacquire, unequal banks, scratch and hidden phases");
    context_failures();
    virtual_owner(1,0); virtual_owner(4,1);
    puts("PASS: private virtual writes/latches survive actual owner grant; failed private backing revokes saved permission");
    port_model();
    routed_owner(1,0); routed_owner(4,1);
    puts("PASS: owner-gated port and memory service, private register-driven routing, real grant and AC/DAC continuation");
    et_guest_banks(1); et_guest_banks(2); et_guest_banks(4);
    puts("PASS: private ET4K banks at every capacity, independent read/write, actual grant, KEY refusal and fault isolation");
    timing_profile();
    qualified_profiles();
    timing_owner(1,0); timing_owner(4,1);
    puts("PASS: virtual raster status through IBM and ET4K ownership gates, AC reset, wrong VM refusal and physical isolation");
    vm_dispatch(1,0); vm_dispatch(4,1);
    puts("PASS: per-VM dispatch, width refusals, fractional clock conversion, ownership epoch and extension fault isolation");
    lifecycle_dispatch(1,0); lifecycle_dispatch(4,1);
    puts("PASS: VM handle lifecycle gates actual IBM/ET4K dispatch, buffered DAC capture, stopped view and recycled bindings");
    entry_control_tests();
    win31_io_dispatch(1,0); win31_io_dispatch(4,1);
    switch_tests(1,0); switch_tests(4,1);
    puts("PASS: VDD native private I/O completion gates actual VGA/ET4K model, exact accumulator, registration and serialized-current proof");
    puts("PASS: Win3.1 VMM scalar I/O adapter, exhaustive low-word IOType refusals, exact binding and accumulator, atomic word OUT, physical handoff and image faults");
    puts("PASS: Win3.1 page fault classification, exact decoded byte read/write, latch retention, mapping gate and private page image fault");
    initial_seed(1,0);
    puts("PASS: captured IBM VGA initial seed, full copy/verify, fault retry, no implicit grant, guest dispatch");
    initial_seed(4,1);
    puts("PASS: captured ET4000AX 1MiB initial seed, private extension clone, physical-source refusal and isolation");
    system_bootstrap(1,0,0);
    system_bootstrap(4,1,0);
    system_bootstrap(4,1,1);
    system_bootstrap(4,1,2);
    system_bootstrap(1,0,3);
    puts("PASS: first system VGA/ET4K bootstrap from untracked hardware, full VRAM, deterministic latches, no aperture writes in capture, backing write/read/alias faults quarantined");
    dos_text_seed(1,0,0);
    dos_text_seed(4,1,0);
    dos_text_seed(1,0,1);
    puts("PASS: independent firmware text startup seed, matching BIOS data, active glyphs only, full clean private VRAM, backing faults and recycled guest isolation");
    return 0;
}
