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
#include "pal_vdd_switch.h"
#include "pal_vdd_context.h"
#include "pal_vdd_runtime.h"
#include "pal_vdd_public.h"
#include "pal_vm_timer.h"
#include "pal_vdd_selected.h"
#include "pal_vdd_system.h"
#include "../windows/win31/pal_grab_read.h"
#include "et4k_owner_map.h"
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
    unsigned measured_reset, ac_repeat_io, ac_reads, status_reads, corrupt_ac;
    unsigned reset_map_change, drop_gc_select, allow_owner_ext, drop_reset_release, corrupt_control;
    unsigned force_bank, force_bank_value, force_clock;
    rg_u8 rgb[3];
    unsigned long io_count, data_writes, aperture_reads, aperture_writes;
    unsigned long bank_writes, block_reads, block_writes;
    unsigned drop_misc, drop_unlock, drop_gc, bad_dac, bank_fail, alias, drop_final_bank;
    rg_offset capacity;
    rg_u8 vram[MAX_VRAM];
    rg_u8 plane[4][4UL*BANK_SIZE], latch[4];
    unsigned owner_key_test, context_pages, context_et, key, key_count, drop_unblank, cr22, live_model;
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
    if (port == (crtc_port()^0x60u) || port == (crtc_port()^0x60u)+1u) return 0xffu;
    if (port == crtc_port() + 1u)
        return v->cr22 && v->crtc_index==0x22u ? v->latch[v->gc[4]&3u] : v->crtc[v->crtc_index];
    if (port == crtc_port() + 6u) {
        ++v->status_reads; v->ac_data = 0;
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
        if(v->ac_repeat_io && (v->attr_index==0x16 || v->attr_index==0x17)) {
            ++v->ac_reads;
            return v->attr[v->attr_index];
        }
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
    if (port == (crtc_port()^0x60u) || port == (crtc_port()^0x60u)+1u) return;
    if (port == crtc_port()) {
        assert(value < 64u);
        if(!v->drop_ext_select || value!=0x36u) v->crtc_index = value;
        return;
    }
    if (port == crtc_port() + 1u) {
        ++v->data_writes;
        assert(v->measured_reset || (v->seq[1] & 0x20u));
        /* Only explicit owner tests permit extension data writes. */
        assert(v->crtc_index <= 0x18u || v->allow_owner_ext);
        if (v->crtc_index < 8u && (v->crtc[0x11] & 0x80u)) return;
        if (v->crtc_index == 0x11u && !(value & 0x80u) && v->drop_unlock) return;
        if(v->crtc_index==0x35u && (v->crtc[0x11]&0x80u))
            value=(rg_u8)((v->crtc[0x35]&0x6fu)|(value&0x90u));
        if(v->corrupt_control && v->crtc_index>=0x31u) value^=1u;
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
        assert((v->seq[0] & 3u) == 1u && (v->measured_reset || (v->seq[1] & 0x20u)));
        if (!v->drop_misc) v->misc = value;
        break;
    case 0x3c4:
        assert(value < 8u);
        v->seq_index = value;
        break;
    case 0x3c5:
        ++v->data_writes;
        if(v->allow_owner_ext && (v->seq_index==6u || v->seq_index==7u)) {
            v->seq[v->seq_index]=(rg_u8)(value^v->corrupt_control);
            break;
        }
        assert(v->seq_index < 5u);
        if (v->seq_index == 1u && ((v->seq[1] ^ value) & ~0x20u))
            assert((v->seq[0] & 3u) == 1u);
        if(v->context_pages && !v->measured_reset && v->seq_index==0u && (value&3u)==1u) v->key=0;
        if(v->seq_index==0u && (v->seq[0]&3u)==1u && (value&3u)==3u) {
            if(v->drop_reset_release) break;
            /* Hypothetical reset-dependent mapping change, to prove
             * refresh uses actual readback rather than old shadow. */
            if(v->reset_map_change) v->gc[6]=0x0eu;
        }
        if(v->drop_unblank && v->seq_index==1u && !(value&0x20u)) break;
        v->seq[v->seq_index] = value;
        if(v->seq_index==1u && v->force_clock) {
            v->seq[1]^=1u;
            v->force_clock=0;
        }
        break;
    case 0x3ce:
        assert(value < 9u);
        if(!v->drop_gc_select || value!=2u) v->gc_index = value;
        break;
    case 0x3cf:
        ++v->data_writes;
        assert(v->measured_reset || (v->seq[1] & 0x20u));
        if (!v->drop_gc || v->gc_index != 8u)
            v->gc[v->gc_index] = value;
        break;
    case 0x3c0:
        if (v->ac_data) {
            ++v->data_writes;
            if(!v->ac_repeat_io) {
                assert((v->seq[1] & 0x20u) && !(v->attr_index & 0x20u));
                assert((v->attr_index & 31u) <= 0x14u);
            }
            if(v->corrupt_ac) value^=1;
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
    case 0x3bf:
        if(v->owner_key_test) {
            assert(v->context_et);
            v->key=value==3u?2u:0u;
            break;
        }
        assert(v->context_et && (v->seq[1]&32u) && value==3u);
        v->key=2; break;
    case 0x3b8: case 0x3d8:
        if(v->owner_key_test && (port!=crtc_port()+4u || value!=0xa0u || v->key!=2u))
            break;
        assert(v->context_et && (v->owner_key_test || (v->seq[1]&32u)) && value==0xa0u &&
               v->key==2 && port==crtc_port()+4u);
        v->key=1; ++v->key_count; break;
    case 0x3cd:
        if(v->context_et) assert(v->key);
        ++v->bank_writes;
        if(v->force_bank) {
            v->bank=(rg_u8)v->force_bank_value;
            v->force_bank=0;
        } else if ((!v->bank_fail || value != 0x11u) &&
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
    assert((m.seq[4]&14u)==6u && (m.gc[6]&15u)==5u);
    if(!m.live_model) {
        assert(m.seq[1]&32u);
        assert(!(m.gc[5]&0x18u) && !(m.gc[1]&15u) &&
               !(m.gc[3]&31u) && m.gc[8]==255u);
    }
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
        if(m.gc[5]&8u) {
            rg_u8 v=255;
            assert(m.live_model);
            for(p=0;p<4u;++p) if(m.gc[7]&(1u<<p))
                v &= (rg_u8)~(m.latch[p]^((m.gc[2]&(1u<<p))?255u:0u));
            *buf++=v;
        } else *buf++=m.latch[m.gc[4]&3u];
        ++pos; ++m.aperture_reads;
    }
    return 1;
}
static int context_write(void *cookie,unsigned off,const rg_u8 *buf,unsigned n)
{
    rg_offset pos=plane_address(off,1);
    unsigned p,mode=m.gc[5]&3u;
    assert(cookie==&m && n && (rg_offset)off+n<=BANK_SIZE && (m.live_model || mode<=1u));
    while(n--) {
        for(p=0;p<4u;++p) if(m.seq[2]&(1u<<p)) {
            if(!m.live_model || mode==1u) m.plane[p][pos]=mode?m.latch[p]:*buf;
            else {
                unsigned j,bit,src,l,mask,result=0,rot=m.gc[3]&7u,op=(m.gc[3]>>3)&3u;
                for(j=0;j<8u;++j) {
                    bit=1u<<j; l=(m.latch[p]&bit)!=0;
                    src=(*buf&(1u<<((j+rot)&7u)))!=0;
                    mask=(m.gc[8]&bit)!=0;
                    if(mode==3u) { mask &= src; src=(m.gc[0]>>p)&1u; }
                    else if(mode==2u) src=(*buf>>p)&1u;
                    else if(m.gc[1]&(1u<<p)) src=(m.gc[0]>>p)&1u;
                    if(op==1u) src &= l;
                    else if(op==2u) src |= l;
                    else if(op==3u) src ^= l;
                    if(mask?src:l) result |= bit;
                }
                m.plane[p][pos]=(rg_u8)result;
            }
        }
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

static void prepare_client(unsigned which,unsigned pages,int et,unsigned buffered,int packed_fixture)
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
    if(packed_fixture) {
        /* v0263 actual extension inventory, shared by both contexts.
         * Do not silently qualify the arbitrary generic mock state. */
        assert(et && pages==4u);
        m.seq[6]=0; m.seq[7]=0xfc; m.attr[0x16]=0;
    }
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
static void context_setup_profile_policy(unsigned pages,int et,unsigned buffered,int packed_fixture)
{
    memset(clients,0,sizeof(clients)); memset(&owner,0,sizeof(owner));
    memset(&base,0,sizeof(base));
    if(et) {
        assert(et4k_context_init(&extended,&context_io,pages*PAL_VGA_MEMORY_BYTES,&m,context_key));
        binding=&extended.base;
    } else {
        base.io=&context_io; base.capacity=PAL_VGA_MEMORY_BYTES; binding=&base;
    }
    prepare_client(0,pages,et,buffered,packed_fixture);
    prepare_client(1,pages,et,buffered,packed_fixture);
    assert(rg_video_owner_init(&owner,&context_ops,&m)==RG_VIDEO_OK);
    assert(rg_video_attach(&owner,&clients[0].slot,&clients[0])==RG_VIDEO_OK);
    assert(rg_video_attach(&owner,&clients[1].slot,&clients[1])==RG_VIDEO_OK);
    assert(rg_video_set_saved(&clients[0].slot,1)==RG_VIDEO_OK);
    assert(rg_video_set_saved(&clients[1].slot,1)==RG_VIDEO_OK);
}
static void context_setup_policy(unsigned pages,int et,unsigned buffered)
{
    context_setup_profile_policy(pages,et,buffered,0);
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
/* Host fixtures bind explicit contexts; selected bootstrap is tested separately. */
unsigned PAL_LIFE_CALL pal_vdd_control_dispatch_native(const PAL_VddControlFrame *f)
{
    return pal_win31_vdd_control_step(&pal_vdd_control_context,f);
}

PAL_Win31VddIoContext pal_vdd_io_context={0};
static unsigned entry_versions,entry_systems,entry_assigned,entry_pages;
static unsigned entry_installed,entry_enabled,entry_routes;
static unsigned entry_route_result;
static unsigned long entry_active;
static PAL_Win31VddBus *entry_bus;
static unsigned bus_maps,bus_reads,bus_writes,bus_ports,bus_model,bus_words;
static unsigned expect_out_closed,expect_out_open;
static void check_owner_out(void);
static unsigned long bus_linear,bus_b800_linear;
static unsigned bus_b800_maps;
static rg_u8 bus_b800_ram[32768UL];
static rg_u8 bus_ram[65536UL];
unsigned long PAL_LIFE_CALL pal_vdd_os_map_resident_a000(void)
{
    assert(pal_vdd_control_context.stage==PAL_VDD_START_HOOKED &&
           pal_vdd_control_context.busy);
    ++bus_maps; return bus_linear;
}
unsigned long PAL_LIFE_CALL pal_vdd_os_map_resident_b800(void)
{
    assert(pal_vdd_control_context.stage==PAL_VDD_START_HOOKED &&
           pal_vdd_control_context.busy);
    ++bus_b800_maps; return bus_b800_linear;
}

unsigned PAL_LIFE_CALL pal_vdd_os_in8(unsigned p)
{
    ++bus_ports;
    return bus_model?mock_in(&m,p):0x5au;
}
void PAL_LIFE_CALL pal_vdd_os_out8(unsigned p,unsigned byte)
{
    check_owner_out();
    ++bus_ports;
    if(bus_model) mock_out(&m,p,(rg_u8)byte);
}
void PAL_LIFE_CALL pal_vdd_os_out16(unsigned p,unsigned word)
{
    check_owner_out();
    ++bus_words;
    if(bus_model) {
        mock_out(&m,p,(rg_u8)word);
        mock_out(&m,p+1u,(rg_u8)(word>>8));
    }
}
static unsigned fence_scope,live_read_scope_loss;
static void (*nv_mem_hook)(void),(*nv_close_hook)(void);
static void run_hook(void (**hook)(void))
{
    void (*fn)(void)=*hook;
    *hook=0;
    if(fn) fn();
}
/* Independent original-layout physical model. Nonzero packed read
 * latch behavior is deliberately opaque: the test checks retention
 * of the actual bus result, not a proposed hardware latch formula. */
static void mock_routed_byte(unsigned off,int text,int write,rg_u8 *value)
{
    rg_offset row,latchrow,flat;
    unsigned p,plane,mask;
    assert(m.live_model);
    if(text) {
        assert((m.seq[4]&14u)==2u && (m.gc[6]&15u)==14u && !m.bank);
        row=off&~1UL; latchrow=off;
        plane=(m.gc[4]&2u)|(off&1u); mask=(off&1u)?10u:5u;
    } else {
        assert((m.seq[4]&14u)==14u && (m.gc[6]&15u)==5u);
        flat=(rg_offset)(write?m.bank&15u:m.bank>>4)*BANK_SIZE+off;
        row=m.context_et?flat/4UL:off&~3UL;
        latchrow=m.context_et?row:off;
        plane=off&3u; mask=1u<<plane;
    }
    assert(row<m.context_pages*BANK_SIZE && latchrow<m.context_pages*BANK_SIZE);
    if(write) {
        assert(!(m.gc[5]&3u) && !(m.gc[1]&15u) && !(m.gc[3]&31u) && m.gc[8]==255u);
        for(p=0;p<4u;++p) if(mask&m.seq[2]&(1u<<p)) m.plane[p][row]=*value;
        ++m.aperture_writes;
    } else {
        assert(!(m.gc[5]&8u));
        *value=m.plane[plane][row];
        for(p=0;p<4u;++p) m.latch[p]=m.plane[p][latchrow];
        ++m.aperture_reads;
    }
}
void PAL_LIFE_CALL pal_vdd_os_read8s(unsigned long at,rg_u8 *buf,unsigned n)
{
    int text=bus_b800_linear && at>=bus_b800_linear && at-bus_b800_linear<32768UL;
    unsigned long off=at-(text?bus_b800_linear:bus_linear);
    assert(n && off+n<=(text?32768UL:65536UL));
    ++bus_reads;
    if(bus_model) {
        if(text || (m.seq[4]&14u)==14u) {
            assert(n==1u); mock_routed_byte((unsigned)off,text,0,buf);
        } else assert(context_read(&m,(unsigned)off,buf,n));
    } else memcpy(buf,(text?bus_b800_ram:bus_ram)+off,n);
    if(live_read_scope_loss) { live_read_scope_loss=0; fence_scope=0; }
    run_hook(&nv_mem_hook);
}
void PAL_LIFE_CALL pal_vdd_os_write8s(unsigned long at,const rg_u8 *buf,unsigned n)
{
    int text=bus_b800_linear && at>=bus_b800_linear && at-bus_b800_linear<32768UL;
    unsigned long off=at-(text?bus_b800_linear:bus_linear);
    rg_u8 data;
    assert(n && off+n<=(text?32768UL:65536UL));
    ++bus_writes;
    if(bus_model) {
        if(text || (m.seq[4]&14u)==14u) {
            assert(n==1u); data=*buf; mock_routed_byte((unsigned)off,text,1,&data);
        } else assert(context_write(&m,(unsigned)off,buf,n));
    } else memcpy((text?bus_b800_ram:bus_ram)+off,buf,n);
    run_hook(&nv_mem_hook);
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
    if(entry_assigned) b[PAL_VDD_APERTURE_WORD]=PAL_VDD_APERTURE_MASK;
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
    assert(cookie==&entry_native && vm==(entry_native.in_control==1u?0UL:100UL) && p->count==entry_ports.count);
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
    assert(entry_control(PAL_VM_SYS_CRITICAL_INIT,0)==PAL_VDD_CONTROL_OK);
    assert(pal_vdd_control_context.stage==PAL_VDD_START_RESERVED && !entry_pages);
    assert(entry_control(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_OK);
    assert(pal_vdd_control_context.stage==PAL_VDD_START_HOOKED);
    assert(entry_control(PAL_VM_INIT_COMPLETE,100)==PAL_VDD_CONTROL_OK);
    assert(pal_vdd_control_context.stage==PAL_VDD_START_CHECKED);
    assert(entry_control(PAL_VM_SYS_VM_INIT,100)==PAL_VDD_CONTROL_OK);
    assert(pal_vdd_control_context.stage==PAL_VDD_START_SYSTEM);
    assert(entry_versions==1 && entry_systems==1 && entry_routes==4);
    assert(entry_pages==32 && entry_installed==entry_ports.count && entry_enabled==entry_installed);
}
static void text_bus_mapping_tests(void)
{
    PAL_Win31VddBus b;
    static const unsigned long addresses[]={0,0xffffffffUL,0x100000UL,
                                0x600001UL,0xffff9000UL,0x50f000UL,0x4f9000UL,
                                0x600000UL,0x510000UL,0x4f8000UL};
    unsigned i,accepted;
    for(i=0;i<sizeof(addresses)/sizeof(addresses[0]);++i) {
        memset(&b,0,sizeof(b)); entry_reset(0);
        bus_linear=0x500000UL; bus_b800_linear=addresses[i];
        bus_maps=bus_b800_maps=bus_reads=bus_writes=bus_ports=0;
        entry_bus=&b;
        assert(entry_control(PAL_VM_SYS_CRITICAL_INIT,0)==PAL_VDD_CONTROL_OK);
        accepted=i<2u || i>=7u;
        assert(entry_control(PAL_VM_DEVICE_INIT,100)==
                    (accepted?PAL_VDD_CONTROL_OK:PAL_VDD_CONTROL_VETO));
        assert(bus_maps==1 && bus_b800_maps==1 && !bus_reads && !bus_writes && !bus_ports);
        if(accepted) {
            assert(b.phase==PAL_VDD_BUS_IDLE && b.live.ready(&b,0xa0000UL,1));
            assert(b.live.ready(&b,0xb8000UL,1)==(i>=7u));
        } else assert(b.phase==PAL_VDD_BUS_FAULT);
        entry_bus=0; pal_win31_vdd_bus_close(&b);
    }
    puts("PASS: optional B800 resident mapping, missing capability, exact overlap/alignment/low-alias and wrapping rejection");
}
static void entry_control_tests(void)
{
    entry_reset(0);
    assert(entry_control(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_VETO);
    assert(!entry_versions && !entry_routes && entry_native.closed);
    assert(entry_control(PAL_VM_SYS_CRITICAL_INIT,0)==PAL_VDD_CONTROL_VETO);
    assert(entry_control(PAL_VM_SYSTEM_EXIT,100)==PAL_VDD_CONTROL_OK && entry_routes==1);
    entry_reset(0);
    entry_route_result=PAL_VDD_CONTROL_VETO;
    assert(entry_control(PAL_VM_SYS_CRITICAL_INIT,0)==PAL_VDD_CONTROL_VETO);
    assert(entry_assigned && entry_native.closed && !entry_versions && !entry_systems);
    assert(entry_control(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_VETO && !entry_pages);
    entry_reset(0);
    assert(entry_control(PAL_VM_SYS_CRITICAL_INIT,0)==PAL_VDD_CONTROL_OK);
    assert(entry_control(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_OK);
    assert(entry_control(PAL_VM_INIT_COMPLETE,101)==PAL_VDD_CONTROL_VETO);
    assert(entry_native.closed && entry_routes==2 && entry_pages==32);
    entry_reset(0);
    assert(entry_control(PAL_VM_SYS_CRITICAL_INIT,0)==PAL_VDD_CONTROL_OK);
    assert(entry_control(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_OK);
    assert(entry_control(PAL_VM_INIT_COMPLETE,100)==PAL_VDD_CONTROL_OK);
    entry_route_result=PAL_VDD_CONTROL_VETO;
    assert(entry_control(PAL_VM_SYS_VM_INIT,100)==PAL_VDD_CONTROL_FATAL);
    assert(entry_native.closed && pal_vdd_control_context.stage==PAL_VDD_START_FAILED);
    entry_init(0);
    assert(entry_control(PAL_VM_CREATE,101)==PAL_VDD_CONTROL_OK && entry_routes==5);
    assert(entry_control(PAL_VM_SYS_VM_TERMINATE,100)==PAL_VDD_CONTROL_OK && !entry_native.closed);
    assert(entry_control(PAL_VM_SYSTEM_EXIT,100)==PAL_VDD_CONTROL_OK && entry_native.closed);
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
static unsigned fence_reentry, fence_list, fence_queries;
static unsigned fence_closes, fence_traps, fence_reads, fence_loss;
static unsigned long fence_fail, fence_badpte;
static unsigned fence_partial, fence_badlow;
static unsigned long vap_current;
static unsigned route_single,route_mode,route_maps,route_fail,route_bad,route_leak,route_partial;
static unsigned route_badlow_after;
static unsigned long route_pte[2][32];
static void check_owner_out(void)
{
    unsigned i,j;
    if(expect_out_open) {
        assert(route_pte[0][0]==0xa0007UL);
        expect_out_open=0;
    }
    if(!expect_out_closed) return;
    for(i=0;i<2u;++i) for(j=0;j<32u;++j) assert(!(route_pte[i][j]&7UL));
    expect_out_closed=0;
}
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
unsigned long PAL_LIFE_CALL pal_vdd_sched_current(void)
{
    ++fence_queries; return route_mode?vap_current:100UL;
}
unsigned long PAL_LIFE_CALL pal_vdd_sched_reentry(void)
{
    return fence_reentry;
}
unsigned long PAL_LIFE_CALL pal_vdd_sched_next(unsigned long vm)
{
    assert(vm==100 || vm==101);
    if(route_mode && route_single) return 100;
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
    if(route_mode) memset(route_pte[vm-100],0,sizeof(route_pte[0]));
    run_hook(&nv_close_hook);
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
        if(!vm && fence_badlow) ptes[31]|=1UL;
        if(!vm && route_badlow_after && route_maps) ptes[0]^=0x1000UL;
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
    assert(cookie==&fence_scope && current==(route_mode?vap_current:100UL));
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
    route_mode=1; route_single=0; vap_current=100;
    route_maps=route_fail=route_bad=route_leak=route_partial=route_badlow_after=0;
    expect_out_closed=expect_out_open=0;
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
    bus_linear=0x500000UL; bus_b800_linear=0x600000UL; bus_b800_maps=0; bus_maps=bus_reads=bus_writes=bus_ports=bus_model=0;
    entry_bus=&bus; entry_init(et); entry_bus=0;
    assert(bus_maps==1 && bus_b800_maps==1 && bus.linear_b800==bus_b800_linear && bus.phase==PAL_VDD_BUS_IDLE);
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
    assert(bus.live.planes==&bus.io && bus.live.ready(&bus,0xb8000UL,1) &&
           bus.live.ready(&bus,0xbffffUL,0) && !bus.live.ready(&bus,0xb7fffUL,1) &&
           !bus.live.ready(&bus,0xc0000UL,0) && !bus.live.ready(&bus,0xb8000UL,2));
    assert(pal_win31_vdd_bus_begin(&bus,&f));
    assert(bus.live.byte(&bus,0xb8000UL,1,src) && bus.live.byte(&bus,0xbffffUL,1,src+1));
    assert(bus.live.byte(&bus,0xb8000UL,0,dst) && bus.live.byte(&bus,0xbffffUL,0,dst+1));
    assert(!memcmp(src,dst,2) && bus_reads==3 && bus_writes==3);
    assert(pal_win31_vdd_bus_end(&bus,1));
    assert(pal_win31_vdd_bus_begin(&bus,&f));
    n=bus_ports; bus.io.ports.out_port(&bus,0x3bc,0);
    assert(bus.phase==PAL_VDD_BUS_FAULT && bus_ports==n);
    assert(!bus.io.write(&bus,0,src,1) && bus_writes==3);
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
    /* No tracked context may not expose actual physical pages. */
    assert(!pal_vdd_page_resolve_native(0xb8,100) && pal_vdd_page_route.failed && !route_maps);
    owner_route_reset(); route_mode=0;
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
    owner_route_reset(); route_mode=0;
    puts("PASS: native page resolver permits switched foreground DOS VM, not former system owner");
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
    PAL_Win31VddFence fence;
    PAL_Win31VddBus bus;
    PAL_Win31VddContext context;
    PAL_VgaOwnerMap owner_map;
    ET4K_OwnerMapState et_owner;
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
           rg_video_producer_drained(&s->producer,&s->registry));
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
    assert(s->event_scope);
    if(!s->setup) ++s->fences;
    fence_reset();
    assert(pal_win31_vdd_fence_v86(&s->fence,&report)==PAL_VDD_FENCE_V86_CLOSED);
    assert(report.expected==(s->setup?1u:2u) && report.low_verified && report.verified==report.expected);
    return 1; /* test also models the separately qualified PM closure */
}
static int switch_arm(void *cookie,const RG_VideoVmRef *ref)
{
    SwitchTest *s=(SwitchTest *)cookie;
    assert(!rg_video_map_ready(&s->map));
    if(ref) assert(rg_video_vm_physical(&s->registry,*ref));
    assert(s->bus.phase==PAL_VDD_BUS_IDLE && s->context.scratch.known==15);
    if(!s->setup) ++s->arms;
    return 1;
}
static const RG_VideoMapOps switch_map_ops={switch_fence,switch_arm};
static int switch_boot_authorize(void *cookie,RG_VideoVmRef ref)
{
    SwitchTest *s=cookie;
    return s->setup && ref.handle==100 && ref.generation==s->vm[0].ref.generation;
}
static int switch_boot_capture(void *cookie,void *storage)
{
    SwitchTest *s=cookie;
    unsigned long writes=m.aperture_writes;
    assert(storage==&clients[0].image);
    assert(pal_win31_vdd_context_initial(&s->context,storage,17));
    assert(m.aperture_writes==writes);
    return 1;
}
static const RG_VideoBootOps switch_boot_ops={switch_boot_authorize,switch_boot_capture};
static void switch_setup_profile(SwitchTest *s,unsigned pages,int et,PAL_VgaQualifiedBoard board)
{
    unsigned i;
    context_setup_profile_policy(pages,et,1,board==PAL_VGA_QUALIFIED_86BOX_ET4K_1024);
    memset(s,0,sizeof(*s));
    switch_mock=s; s->setup=s->scope_ok=s->route_ok=s->event_scope=1;
    owner_route_reset(); bus_linear=0x500000UL; bus_b800_linear=0x600000UL; bus_model=1;
    entry_bus=&s->bus; entry_init(et); entry_bus=0;
    for(i=0;i<2u;++i) assert(rg_video_detach(&clients[i].slot)==RG_VIDEO_OK);
    memset(&owner,0,sizeof(owner));
    assert(rg_video_owner_init(&owner,&pal_win31_vdd_context_ops,&s->context)==RG_VIDEO_OK);
    assert(rg_video_vm_init(&s->registry,&owner)==RG_VIDEO_OK);
    /* The fixture's saved guest is from the same board/model; only
     * the transport changes, not the stable binding or capacity. */
    if(et) assert(et4k_context_init(&extended,&s->bus.io,pages*PAL_VGA_MEMORY_BYTES,&m,context_key));
    else base.io=&s->bus.io;
    memset(&clients[0].slot,0,sizeof(clients[0].slot)); /* fresh startup record */
    assert(rg_video_vm_create(&s->registry,&s->vm[0],&clients[0].slot,
                              &clients[0].image,100,1)==RG_VIDEO_OK);
    route_single=1;
    clients[0].image.valid=0;
    assert(rg_video_producer_bind(&s->producer,&s->registry));
    s->fence.control=&pal_vdd_control_context; s->fence.registry=&s->registry;
    s->fence.producer=&s->producer; s->fence.scope=fence_proof; s->fence.scope_cookie=&fence_scope;
    if(board==PAL_VGA_QUALIFIED_86BOX_ET4K_1024)
        assert(et4k_owner_map_bind(&s->owner_map,&s->et_owner,&extended));
    else if(board==PAL_VGA_QUALIFIED_86BOX_IBM_256)
        assert(pal_vga_owner_map_bind_ibm(&s->owner_map,binding));
    assert(pal_win31_vdd_context_bind(&s->context,&s->bus,&s->fence,binding,
           transfer_buf,sizeof(transfer_buf),board==PAL_VGA_QUALIFIED_NONE?0:&s->owner_map));
    pal_vdd_control_context.stage=PAL_VDD_START_SYSTEM_INIT;
    assert(rg_video_map_bootstrap(&s->map,&s->registry,&switch_map_ops,s,s->vm[0].ref,
                                  &switch_boot_ops,s)==RG_MAP_OK);
    pal_vdd_control_context.stage=PAL_VDD_START_SYSTEM;
    assert(rg_video_vm_create(&s->registry,&s->vm[1],&clients[1].slot,
                              &clients[1].image,101,0)==RG_VIDEO_OK);
    assert(rg_video_vm_publish(&s->registry,s->vm[1].ref,1)==RG_VIDEO_OK);
    assert(rg_video_vm_ready(&s->registry,s->vm[1].ref)==RG_VIDEO_OK);
    route_single=0;
    assert(rg_video_transition_bind(&s->transition,&s->map,&s->producer));
    s->sw.control=&pal_vdd_control_context; s->sw.transition=&s->transition;
    s->sw.scope=switch_scope; s->sw.routes=switch_routes; s->sw.cookie=s;
    s->setup=0;
}
static void switch_setup(SwitchTest *s,unsigned pages,int et)
{
    switch_setup_profile(s,pages,et,PAL_VGA_QUALIFIED_NONE);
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
    unsigned long prior,ticket,handle;
    unsigned p;
    switch_setup(&s,pages,et);
    prior=m.io_count;
    assert(switch_focus(&s,101,2)==PAL_SWITCH_IGNORED && !s.schedules);
    assert(switch_focus(&s,101,PAL_VDD_DEVICE_ID)==PAL_SWITCH_ACCEPTED);
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED);
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED);
    assert(s.schedules==1 && s.outstanding && s.transition.phase==RG_TRANS_READY &&
           m.io_count==prior && !s.fences);
    ticket=s.ticket; handle=s.outstanding;
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED &&
           s.schedules==1 && s.sw.handle==handle && s.ticket==ticket);
    assert(pal_win31_vdd_switch_event(&s.sw,100,ticket+1) && s.sw.handle==handle);
    assert(switch_deliver(&s));
    assert(s.fences==1 && s.arms==1 && s.route_checks==1 && !s.sw.handle);
    assert(rg_video_map_physical(&s.map,s.vm[1].ref) &&
           rg_video_producer_drained(&s.producer,&s.registry));
    for(p=0;p<4u;++p) assert(!memcmp(clients[1].bytes+p*pages*BANK_SIZE,m.plane[p],pages*BANK_SIZE));
    assert(s.context.scratch.known==15 && s.bus.phase==PAL_VDD_BUS_IDLE);
    s.event_scope=0;
    assert(pal_win31_vdd_switch_event(&s.sw,100,ticket) && s.fences==1);
    s.event_scope=1;
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && s.schedules==2);
    assert(switch_deliver(&s));
    assert(s.fences==2 && s.arms==2 && s.route_checks==2 &&
           rg_video_map_physical(&s.map,s.vm[0].ref) && s.producer.phase==RG_PRODUCER_DRAINED);
    /* Same-target event qualifies routes but leaves admission drained. */
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED);
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && s.schedules==3);
    assert(switch_deliver(&s) && s.fences==2 && s.route_checks==3 &&
           s.producer.phase==RG_PRODUCER_DRAINED);
    /* Mandatory stop cancels only the exact queued generation. */
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED);
    stale=s.vm[1].ref; ++stale.generation;
    ticket=s.ticket; handle=s.outstanding;
    assert(pal_win31_vdd_switch_forget(&s.sw,stale) && s.sw.handle==handle);
    assert(pal_win31_vdd_switch_forget(&s.sw,s.vm[1].ref) && !s.sw.handle &&
           s.transition.phase==RG_TRANS_IDLE && s.cancels==1);
    assert(pal_win31_vdd_switch_event(&s.sw,100,ticket) && s.fences==2);
    s.cancels=0;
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
    assert(switch_focus(&s,101,0)==PAL_SWITCH_FATAL && s.schedules==1 &&
           s.transition.phase==RG_TRANS_FAULT && !s.fences && m.io_count==prior);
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
    switch_setup(&s,pages,et);
    pal_vga_scratch_forget(&s.context.scratch);
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED);
    assert(!switch_deliver(&s) && s.bus.phase==PAL_VDD_BUS_FAULT &&
           s.map.phase==RG_MAP_FAULT && !rg_video_map_physical(&s.map,s.vm[1].ref));
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: deferred VDD selection: focus schedules once, coalesces, resident bus initial capture, full VRAM and reverse capture/restore, reverse grant, stale target/ticket, cancel and terminal failures");
}
/* Actual resident dispatch, switch, capture and replay with native
 * instructions replaced by the same register/VRAM model as v0258. */
static void owner_port_tests(unsigned pages,int et)
{
    SwitchTest s;
    PAL_Win31VddIoContext io={0},wrong;
    unsigned long acc,prior,memwrites;
    unsigned words,status;
    switch_setup(&s,pages,et);
    io.native=&entry_native; io.map=&s.map; io.physical=&s.context;
    io.verify_current=entry_proof; io.proof_cookie=&entry_active;
    entry_active=100;
    status=(m.misc&1u)?0x3da:0x3ba;
    acc=0xabcd1234UL;
    prior=m.io_count;
    assert(!pal_win31_vdd_io_complete(&io,&acc,101,0,status));
    assert(!pal_win31_vdd_io_complete(&io,&acc,100,12,0x3c8));
    assert(!pal_win31_vdd_io_complete(&io,&acc,100,0x2c,0x3ce));
    assert(!pal_win31_vdd_io_complete(&io,&acc,100,4,0x3bc));
    wrong=io; wrong.physical=0;
    assert(!pal_win31_vdd_io_complete(&wrong,&acc,100,0,status));
    entry_active=101; /* proof alone cannot substitute for actual current */
    assert(!pal_win31_vdd_io_complete(&io,&acc,101,0,status));
    entry_active=100;
    s.context.port_busy=1;
    assert(!pal_win31_vdd_io_complete(&io,&acc,100,0,status));
    s.context.port_busy=0;
    assert(m.io_count==prior && acc==0xabcd1234UL);

    assert(pal_win31_vdd_io_complete(&io,&acc,100,0,status) && acc==0xabcd1200UL);
    acc=0xfeed0013UL;
    assert(pal_win31_vdd_io_complete(&io,&acc,100,4,0x3c0) && acc==0xfeed0013UL);
    assert(m.ac_data && s.context.access.attr_data && s.context.access.attr_index==0x13);
    m.bad_dac_state=1;
    assert(pal_win31_vdd_io_complete(&io,&acc,100,0,0x3c7));
    assert(!(s.context.access.known&PAL_VGA_KNOWN_DAC));
    m.bad_dac_state=0;
    acc=0xface007bUL;
    assert(pal_win31_vdd_io_complete(&io,&acc,100,4,0x3c8));
    assert(pal_vga_access_ready(&s.context.access));
    acc=0x12340016UL; assert(pal_win31_vdd_io_complete(&io,&acc,100,4,0x3c9));
    acc=0x12340017UL; assert(pal_win31_vdd_io_complete(&io,&acc,100,4,0x3c9));
    assert(s.context.access.dac_index==123 && s.context.access.dac_component==2 &&
           s.context.access.pending[0]==22 && s.context.access.pending[1]==23);
    words=bus_words; acc=0x1234a508UL;
    assert(pal_win31_vdd_io_complete(&io,&acc,100,12,0x3ce) && acc==0x1234a508UL);
    assert(bus_words==words+1 && m.gc_index==8 && m.gc[8]==0xa5);
    if(et) {
        acc=0x12340021UL;
        assert(pal_win31_vdd_io_complete(&io,&acc,100,4,0x3cd) && m.bank==0x21);
    }
    assert(s.context.scratch.known==15);
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    assert(clients[0].image.access.attr_data && clients[0].image.access.attr_index==0x13);
    assert(clients[0].image.access.dac_component==2 &&
           clients[0].image.access.pending[0]==22 && clients[0].image.access.pending[1]==23);
    assert(clients[0].image.regs.gc[8]==0xa5);
    vap_current=101; entry_active=101;
    acc=0xdeadbeefUL;
    assert(pal_win31_vdd_io_complete(&io,&acc,101,0,0x3cc) &&
           acc==(0xdeadbe00UL|m.misc));
    entry_active=100; prior=m.io_count;
    assert(!pal_win31_vdd_io_complete(&io,&acc,100,0,0x3cc) && m.io_count==prior);
    vap_current=100;
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    assert(m.ac_data && m.attr_index==0x13 && m.dac_pos==123u*3u+2u);
    acc=24; assert(pal_win31_vdd_io_complete(&io,&acc,100,4,0x3c9));
    assert(m.dac[123u*3u]==22 && m.dac[123u*3u+1u]==23 && m.dac[123u*3u+2u]==24);
    puts("PASS: resident foreground byte/word port dispatch, current owner and AL gate, DAC/AC continuation across two switches");

    /* Unproven direct access is now an admission refusal, not a
     * mapping followed by lost scratch. Port-only context remains. */
    switch_setup(&s,pages,et);
    pal_vdd_page_route.fence=&s.fence; pal_vdd_page_route.map=&s.map;
    pal_vdd_page_route.context=&s.context;
    assert(s.context.scratch.known==15);
    vap_current=101;
    assert(!pal_vdd_page_resolve_native(0xa0,101) && pal_vdd_page_route.failed &&
           !route_maps && s.context.scratch.known==15);
    switch_setup(&s,pages,et);
    pal_vdd_page_route.fence=&s.fence; pal_vdd_page_route.map=&s.map;
    pal_vdd_page_route.context=&s.context;
    memwrites=m.aperture_writes;
    assert(!pal_vdd_page_resolve_native(0xa0,100) &&
           pal_vdd_page_route.admission==PAL_VGA_ADMIT_UNPROVEN && pal_vdd_page_route.failed &&
           pal_vdd_page_route.failure==PAL_PAGE_FAIL_ADMISSION &&
           pal_win31_vdd_page_diagnostic(&pal_vdd_page_route,0xa0)==0x7500u &&
           pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==0x7ea001UL &&
           s.context.scratch.known==15 && !route_pte[0][0] && !route_maps &&
           m.aperture_writes==memwrites);
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: missing owner route refuses direct mapping before VRAM access, retains known scratch");
}
static void native_owner_write(SwitchTest *s,unsigned port,unsigned long value,int word)
{
    assert(pal_win31_vdd_context_port(&s->context,&s->map,100,
                 word?PAL_WIN31_IO_WORD_OUT:PAL_WIN31_IO_BYTE_OUT,port,&value));
}
static void coverage_setup(SwitchTest *s,unsigned pages,int et)
{
    switch_setup_profile(s,pages,et,et?PAL_VGA_QUALIFIED_86BOX_ET4K_1024:
                                      PAL_VGA_QUALIFIED_86BOX_IBM_256);
    assert(s->owner_map.valid && s->owner_map.coverage.store==clients[0].image.store);
    /* Select the previously qualified sequential layout with all
     * owner mapping ports observed before any page is exposed. */
    native_owner_write(s,0x3c4,0x0604,1);
    native_owner_write(s,0x3ce,0x0005,1);
    native_owner_write(s,0x3ce,0x0506,1);
    if(et) native_owner_write(s,0x3cd,0,0);
    pal_vdd_page_route.fence=&s->fence; pal_vdd_page_route.map=&s->map;
    pal_vdd_page_route.context=&s->context;
}
/* Actual native route decisions, injected failures at each major
 * demand-map boundary. Exact compact status must preserve the
 * reason without any diagnostic read/mapping/retirement. */
static void page_diagnostic_tests(unsigned pages,int et)
{
    SwitchTest s;
    PAL_Win31VddPageRoute *p=&pal_vdd_page_route;
    unsigned reads,ports;
    coverage_setup(&s,pages,et);
    assert(pal_vdd_page_resolve_native(0xa0,100) && p->failure==PAL_PAGE_FAIL_NONE);
    assert(route_maps==1);
    assert(!pal_vdd_page_resolve_native(0xa0,100) &&
           p->failure==PAL_PAGE_FAIL_FENCE &&
           p->report.pte_alias==1u && p->report.observed_pte==0xa0007UL &&
           pal_win31_vdd_page_diagnostic(p,0xa0)==0x7a07u && route_maps==1);
    coverage_setup(&s,pages,et); fence_reentry=1;
    reads=fence_reads; ports=m.io_count;
    assert(!pal_vdd_page_resolve_native(0xa0,100) && p->failure==PAL_PAGE_FAIL_REENTRY &&
           pal_win31_vdd_page_diagnostic(p,0xa0)==0x7206u &&
           !route_maps && fence_reads==reads && m.io_count==ports);
    coverage_setup(&s,pages,et); fence_scope=0;
    assert(!pal_vdd_page_resolve_native(0xa0,100) && p->failure==PAL_PAGE_FAIL_PLATFORM &&
           pal_win31_vdd_page_diagnostic(p,0xa0)==0x7208u && !route_maps);
    coverage_setup(&s,pages,et); fence_badlow=1;
    assert(!pal_vdd_page_resolve_native(0xa0,100) && p->failure==PAL_PAGE_FAIL_FENCE &&
           p->report.pte_alias==2u && p->report.page==0xbfu &&
           pal_win31_vdd_page_diagnostic(p,0xa0)==0x7bf9u && !route_maps);
    coverage_setup(&s,pages,et); route_fail=1;
    assert(!pal_vdd_page_resolve_native(0xa0,100) && p->failure==PAL_PAGE_FAIL_FENCE &&
           pal_win31_vdd_page_diagnostic(p,0xa0)==0x7804u &&
           route_maps==1 && s.map.phase==RG_MAP_FAULT);
    coverage_setup(&s,pages,et); route_bad=1;
    assert(!pal_vdd_page_resolve_native(0xa0,100) && p->failure==PAL_PAGE_FAIL_FENCE &&
           p->report.pte_alias==1u && p->report.observed_pte==0xa1007UL &&
           pal_win31_vdd_page_diagnostic(p,0xa0)==0x7c07u &&
           route_maps==1 && s.map.phase==RG_MAP_FAULT);
    coverage_setup(&s,pages,et); route_badlow_after=1;
    assert(!pal_vdd_page_resolve_native(0xa0,100) && p->failure==PAL_PAGE_FAIL_FENCE &&
           p->report.pte_alias==2u && p->report.observed_pte==0xa1007UL &&
           pal_win31_vdd_page_diagnostic(p,0xa0)==0x7d07u &&
           route_maps==1 && s.map.phase==RG_MAP_FAULT);
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: native demand-page failure evidence, reentry/scope gates, exact high/low pre/post PTE and failure encoding; no retry or weakened mapping");
}
static void coverage_owner_capture(unsigned pages,int et)
{
    SwitchTest s;
    unsigned p;
    rg_offset oldrow,chosen,second;
    rg_u8 changed[4],latch[4],got;
    coverage_setup(&s,pages,et);
    oldrow=s.context.scratch.address;
    assert(oldrow==17 && pal_vdd_page_resolve_native(0xa0,100));
    assert(!s.context.scratch.known && !pal_vga_coverage_clean(&s.owner_map.coverage,oldrow));
    assert(pal_vga_coverage_clean(&s.owner_map.coverage,4096));
    for(p=0;p<4;++p) m.plane[p][oldrow]=changed[p]=(rg_u8)(0x69u+p*29u);
    if(et) {
        native_owner_write(&s,0x3cd,0x11,0);
        second=65536UL+17;
        assert(!pal_vga_coverage_clean(&s.owner_map.coverage,second) &&
               pal_vga_coverage_clean(&s.owner_map.coverage,second+4096));
        for(p=0;p<4;++p) m.plane[p][second]=(rg_u8)(0xa1u+p);
    }
    for(p=0;p<4;++p) m.latch[p]=latch[p]=(rg_u8)(0x29u+43u*p);
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    chosen=clients[0].image.scratch_address;
    assert(chosen!=oldrow && clients[0].image.valid &&
           !memcmp(clients[0].image.latches.bytes,latch,4));
    for(p=0;p<4;++p) {
        assert(clients[0].image.store->read(clients[0].image.store->cookie,
             p*(binding->capacity/4UL)+oldrow,&got,1) && got==changed[p]);
    }
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    assert(s.owner_map.valid && s.owner_map.exposed==0 &&
           s.context.scratch.address==chosen && s.context.scratch.known==15 &&
           !memcmp(m.latch,latch,4));
    for(p=0;p<4;++p) assert(m.plane[p][oldrow]==changed[p]);
    puts("PASS: qualified owner page and bank exposure chooses an untouched backing row, exact latch and VRAM roundtrip");
    /* Sequential coverage: base rejects the final page directly.
     * Extended last-bank change closes the whole existing aperture
     * before OUT because the UNION would exhaust clean coverage.
     * Individual later page grants remain admissible until the last. */
    coverage_setup(&s,pages,et);
    for(p=0;p<(et?16u:15u);++p) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
    if(et) {
        for(p=1;p<pages-1u;++p) native_owner_write(&s,0x3cd,p*17u,0);
        expect_out_closed=1;
        native_owner_write(&s,0x3cd,(pages-1u)*17u,0);
        assert(!expect_out_closed && !s.owner_map.exposed && s.owner_map.coverage.store);
        for(p=0;p<15u;++p) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
    }
    {
        PAL_VgaScratchCoverage before=s.owner_map.coverage;
        PAL_VgaScratchShadow shadow=s.context.scratch;
        unsigned long mask=s.owner_map.exposed,writes=m.aperture_writes;
        unsigned maps=route_maps;
        rg_offset last=binding->capacity/4UL-1UL;
        for(p=0;p<binding->capacity/4UL/PAL_VGA_ROW_GROUP-1UL;++p)
            assert(!pal_vga_coverage_clean(&before,(rg_offset)p*PAL_VGA_ROW_GROUP));
        assert(pal_vga_coverage_clean(&before,last));
        assert(pal_vga_owner_map_expose(&s.owner_map,0xaf000UL,&s.context.scratch)==PAL_VGA_ADMIT_MEDIATE);
        assert(!pal_vdd_page_resolve_native(0xaf,100) &&
               pal_vdd_page_route.admission==PAL_VGA_ADMIT_MEDIATE && pal_vdd_page_route.failed &&
               route_maps==maps && !route_pte[0][15] && m.aperture_writes==writes &&
               s.owner_map.exposed==mask && s.owner_map.coverage.store==before.store &&
               !memcmp(s.owner_map.coverage.dirty,before.dirty,sizeof(before.dirty)) &&
               s.context.scratch.address==shadow.address && s.context.scratch.known==shadow.known &&
               !memcmp(s.context.scratch.bytes,shadow.bytes,4u));
        for(p=0;p<4u;++p) {
            m.plane[p][17]=changed[p]=(rg_u8)(0xa1u+13u*p);
            m.latch[p]=latch[p]=(rg_u8)(0x79u+7u*p);
        }
        /* Host-only proof the preserved ledger still supports safe
         * capture. Native refusal is terminal, not resumable. */
        assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
        assert(clients[0].image.scratch_address==last && clients[0].image.valid &&
               !memcmp(clients[0].image.latches.bytes,latch,4));
        assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
        for(p=0;p<4u;++p) assert(m.plane[p][17]==changed[p] && m.latch[p]==latch[p]);
    }
    puts("PASS: sequential last-clean admission refuses direct page without consuming history, pre-fences last bank and retains exact capture/replay");
    /* Unknown layout is itself a distinct refusal; old history and
     * scratch are not forfeited by an attempted but ungranted page. */
    coverage_setup(&s,pages,et);
    assert(pal_vdd_page_resolve_native(0xa0,100));
    expect_out_closed=1;
    native_owner_write(&s,0x3ce,0x0006,1);
    assert(!expect_out_closed && s.owner_map.coverage.store && !s.owner_map.exposed && !s.context.scratch.known);
    {
        PAL_VgaScratchCoverage before=s.owner_map.coverage;
        unsigned maps=route_maps;
        assert(!pal_vdd_page_resolve_native(0xa0,100) &&
               pal_vdd_page_route.admission==PAL_VGA_ADMIT_UNPROVEN &&
               route_maps==maps && !s.owner_map.exposed &&
               s.owner_map.coverage.store==before.store &&
               !memcmp(s.owner_map.coverage.dirty,before.dirty,sizeof(before.dirty)));
    }
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: unsupported intermediate layout refuses direct page without destroying old coverage");
}
/* Full-capacity sequential owner mediation uses actual aperture
 * operations, not backing emulation. Independent physical model;
 * exact scratch survives after EVERY old backing group is dirty. */
static void live_owner_byte(unsigned pages,int et)
{
    SwitchTest s;
    RG_VideoVmRef ref,bad;
    rg_offset row,size=(rg_offset)pages*BANK_SIZE,readrow;
    rg_u8 value,latch[4],original[4],expected[4],seq[5],gc[9],index,gi,bank;
    unsigned p,j,maps,phase,dacpos,key_count;
    unsigned long reads,writes,ports;
    coverage_setup(&s,pages,et);
    ref=s.vm[0].ref; bad=ref; ++bad.generation;
    native_owner_write(&s,0x3c4,0x0f02,1);
    native_owner_write(&s,0x3ce,0x0001,1);
    native_owner_write(&s,0x3ce,0x0003,1);
    native_owner_write(&s,0x3ce,0xff08,1);
    for(p=0;p<(et?16u:15u);++p) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
    if(et) {
        for(p=1;p<pages-1u;++p) native_owner_write(&s,0x3cd,p*17u,0);
        expect_out_closed=1;
        native_owner_write(&s,0x3cd,pages-1u,0); /* read bank 0, last write bank */
        for(p=0;p<15u;++p) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
    }
    assert(pal_vga_owner_map_expose(&s.owner_map,0xaf000UL,&s.context.scratch)==PAL_VGA_ADMIT_MEDIATE);
    maps=route_maps; row=size-1UL; readrow=65534UL;
    for(p=0;p<4u;++p) original[p]=m.plane[p][row];
    m.live_model=1;
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    value=0x99;
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,bad,0xaf,0xafffeUL,1,0,&value)==PAL_VGA_LIVE_REFUSED);
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xae,0xafffeUL,1,0,&value)==PAL_VGA_LIVE_REFUSED);
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xaf,0xafffeUL,2,0,&value)==PAL_VGA_LIVE_REFUSED);
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xb8,0xb8000UL,1,0,&value)==PAL_VGA_LIVE_REFUSED);
    assert(value==0x99 && m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    assert(pal_vga_owner_byte(&s.owner_map,&s.context.scratch,0xafffeUL,0,&value)==PAL_VGA_LIVE_REFUSED);
    /* Read from actual physical read bank, not the write bank or old image. */
    for(p=0;p<4u;++p) latch[p]=m.plane[p][readrow];
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xaf,0xafffeUL,1,0,&value)==PAL_VGA_LIVE_DONE);
    assert(value==latch[m.gc[4]&3u] && !memcmp(m.latch,latch,4u) &&
           m.aperture_reads==reads+1 && m.aperture_writes==writes && !s.owner_map.exposed &&
           s.context.scratch.address==row && s.context.scratch.known==15u &&
           !memcmp(s.context.scratch.bytes,original,4u) && route_maps==maps);
    for(j=0;j<2u;++j) for(p=0;p<32u;++p) assert(!route_pte[j][p]);
    value=0x6b;
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xaf,0xafffeUL,1,1,&value)==PAL_VGA_LIVE_DONE);
    assert(m.aperture_reads==reads+1 && m.aperture_writes==writes+1 && !memcmp(m.latch,latch,4u));
    for(p=0;p<4u;++p) assert(m.plane[p][row-1UL]==0x6b && m.plane[p][row]==original[p]);
    for(row=0;row<size;row+=4096UL) assert(!pal_vga_coverage_clean(&s.owner_map.coverage,row));
    row=size-1UL;
    /* The exact row, not its entire dirty group, is the witness.
     * Other pages can still be granted directly. No global slowdown. */
    assert(pal_vdd_page_resolve_native(0xa0,100) && s.context.scratch.known==15u);
    assert(pal_vga_owner_map_expose(&s.owner_map,0xaf000UL,&s.context.scratch)==PAL_VGA_ADMIT_MEDIATE);
    if(et) {
        native_owner_write(&s,0x3cd,0,0);
        assert(pal_vdd_page_resolve_native(0xaf,100));
        assert(s.context.scratch.known==15u);
        expect_out_closed=1;
        native_owner_write(&s,0x3cd,pages-1u,0);
        assert(!expect_out_closed && !s.owner_map.exposed && s.context.scratch.known==15u);
    }
    /* Dependent write to the actual witness. Preserve old latches even
     * across bank changes: mode1 ignores CPU data, mask selects planes. */
    native_owner_write(&s,0x3c4,0x0b02,1);
    native_owner_write(&s,0x3ce,0x0105,1);
    /* Deliberately leave hidden AC and DAC phases noncanonical. */
    native_owner_write(&s,0x3c0,0x25,0);
    native_owner_write(&s,0x3c8,123,0);
    native_owner_write(&s,0x3c9,12,0);
    assert(m.ac_data && m.dac_pos%3u==1u);
    native_owner_write(&s,0x3c4,(unsigned long)(m.seq[1]&~0x20u)*256UL+1UL,1);
    memcpy(seq,m.seq,5); memcpy(gc,m.gc,9);
    index=m.seq_index; gi=m.gc_index; bank=m.bank;
    phase=m.ac_data; dacpos=m.dac_pos; key_count=m.key_count;
    reads=m.aperture_reads; writes=m.aperture_writes;
    value=0xe1;
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xaf,0xaffffUL,1,1,&value)==PAL_VGA_LIVE_DONE);
    for(p=0;p<4u;++p) {
        expected[p]=(0xbu&(1u<<p))?latch[p]:original[p];
        assert(m.plane[p][row]==expected[p] && s.context.scratch.bytes[p]==expected[p]);
    }
    assert(!memcmp(m.latch,latch,4u) && m.aperture_reads==reads+12 && m.aperture_writes==writes+14 &&
           !memcmp(seq,m.seq,5) && !memcmp(gc,m.gc,9) && index==m.seq_index && gi==m.gc_index &&
           bank==m.bank && phase==m.ac_data && dacpos==m.dac_pos && key_count==m.key_count);
    assert(s.context.scratch.known==15u && s.context.scratch.address==row &&
           s.owner_map.coverage.store==clients[0].image.store && s.bus.phase==PAL_VDD_BUS_IDLE);
    for(p=0;p<4u;++p) assert(clients[0].bytes[p*size+row]==original[p]);
    /* Mode zero with partial mask + XOR consumes old latches;
     * modes two and three also use the same real byte path. */
    native_owner_write(&s,0x3c4,(unsigned long)(m.seq[1]|0x20u)*256UL+1UL,1);
    native_owner_write(&s,0x3c4,0x0f02,1);
    native_owner_write(&s,0x3ce,0x0005,1);
    native_owner_write(&s,0x3ce,0x1803,1);
    native_owner_write(&s,0x3ce,0x3c08,1);
    value=0xa5;
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xaf,0xaffffUL,1,1,&value)==PAL_VGA_LIVE_DONE);
    for(p=0;p<4u;++p) {
        expected[p]=(rg_u8)(latch[p]^(0xa5u&0x3cu));
        assert(s.context.scratch.bytes[p]==expected[p] && m.plane[p][row]==expected[p]);
    }
    native_owner_write(&s,0x3ce,0x0003,1);
    native_owner_write(&s,0x3ce,0x0205,1);
    value=5;
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xaf,0xaffffUL,1,1,&value)==PAL_VGA_LIVE_DONE);
    for(p=0;p<4u;++p) {
        expected[p]=(rg_u8)((((5u>>p)&1u)?0x3cu:0u)|(latch[p]&0xc3u));
        assert(s.context.scratch.bytes[p]==expected[p] && m.plane[p][row]==expected[p]);
    }
    native_owner_write(&s,0x3ce,0x0au*256u,1);
    native_owner_write(&s,0x3ce,0x0305,1);
    value=0x0f;
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xaf,0xaffffUL,1,1,&value)==PAL_VGA_LIVE_DONE);
    for(p=0;p<4u;++p) {
        expected[p]=(rg_u8)((((10u>>p)&1u)?0x0cu:0u)|(latch[p]&0xf3u));
        assert(s.context.scratch.bytes[p]==expected[p] && m.plane[p][row]==expected[p]);
    }
    assert(!memcmp(m.latch,latch,4u));
    /* Real read mode 1 changes actual latches and returns a compare,
     * independent of the CPU data previously written to the witness. */
    native_owner_write(&s,0x3ce,0x0502,1);
    native_owner_write(&s,0x3ce,0x0f07,1);
    native_owner_write(&s,0x3ce,0x0805,1);
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xaf,0xafffeUL,1,0,&value)==PAL_VGA_LIVE_DONE);
    {
        rg_u8 compare=255;
        for(p=0;p<4u;++p) {
            latch[p]=m.plane[p][readrow];
            compare &= (rg_u8)~(latch[p]^((5u&(1u<<p))?255u:0u));
        }
        assert(value==compare && !memcmp(m.latch,latch,4u));
    }
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    assert(clients[0].image.scratch_address==row && clients[0].image.valid &&
           !memcmp(clients[0].image.latches.bytes,latch,4u));
    for(p=0;p<4u;++p) assert(clients[0].bytes[p*size+row]==expected[p]);
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    for(p=0;p<4u;++p) assert(m.plane[p][row]==expected[p] && m.latch[p]==latch[p]);
    puts("PASS: live sequential owner byte, all write modes/read compare, complete dirty coverage, exact scratch and latch/VRAM switch roundtrip");
    /* Scope/fence failure prevents any hardware access, and latch
     * snapshot cleanup/readback failure never executes guest write. */
    coverage_setup(&s,pages,et); ref=s.vm[0].ref;
    reads=m.aperture_reads; writes=m.aperture_writes; ports=m.io_count;
    fence_fail=100;
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xa0,0xa0011UL,1,0,&value)==PAL_VGA_LIVE_FAULT);
    assert(m.aperture_reads==reads && m.aperture_writes==writes && m.io_count==ports &&
           s.bus.phase==PAL_VDD_BUS_FAULT && !s.owner_map.valid && !s.context.scratch.known);
    coverage_setup(&s,pages,et); ref=s.vm[0].ref;
    native_owner_write(&s,0x3c4,0x0f02,1);
    native_owner_write(&s,0x3ce,0x0105,1);
    native_owner_write(&s,0x3ce,0x7f08,1);
    m.drop_gc=1; m.live_model=1; reads=m.aperture_reads; writes=m.aperture_writes;
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xa0,0xa0011UL,1,1,&value)==PAL_VGA_LIVE_FAULT);
    assert(m.aperture_reads==reads && m.aperture_writes==writes &&
           s.bus.phase==PAL_VDD_BUS_FAULT && !s.owner_map.valid && !s.context.scratch.known);
    coverage_setup(&s,pages,et); ref=s.vm[0].ref;
    native_owner_write(&s,0x3c4,0x0f02,1);
    native_owner_write(&s,0x3ce,0x0105,1);
    native_owner_write(&s,0x3c4,(unsigned long)(m.seq[1]&~0x20u)*256UL+1UL,1);
    m.drop_unblank=1; m.live_model=1; reads=m.aperture_reads; writes=m.aperture_writes;
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xa0,0xa0011UL,1,1,&value)==PAL_VGA_LIVE_FAULT);
    assert(m.aperture_reads==reads+12 && m.aperture_writes==writes+13 &&
           s.bus.phase==PAL_VDD_BUS_FAULT && !s.context.scratch.known);
    coverage_setup(&s,pages,et); ref=s.vm[0].ref;
    m.live_model=1; reads=m.aperture_reads; writes=m.aperture_writes;
    live_read_scope_loss=1; value=0x77;
    assert(pal_win31_vdd_context_byte(&s.context,&s.map,ref,0xa0,0xa0011UL,1,0,&value)==PAL_VGA_LIVE_FAULT);
    assert(m.aperture_reads==reads+1 && m.aperture_writes==writes && value==0x77 &&
           s.bus.phase==PAL_VDD_BUS_FAULT && !s.owner_map.valid && !s.context.scratch.known);
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: live owner fence, mapping/unblank snapshot failures and post-read scope loss quarantine without guest publication");
}
static void coverage_inactive_writes(unsigned pages,int et)
{
    SwitchTest s;
    PAL_VgaOwnerMapOps restricted;
    PAL_VgaScratchCoverage before;
    unsigned port,index,words,closes;
    unsigned long reads,writes;
    rg_u8 latch[4];
    int mono;
    for(mono=0;mono<2;++mono) {
        coverage_setup(&s,pages,et);
        /* Seed both sides of the simulated IOAS decode consistently. */
        m.misc=(rg_u8)((m.misc&0xfeu)|(mono?0u:1u));
        s.owner_map.regs->misc=m.misc;
        port=mono?0x3d4u:0x3b4u;
        native_owner_write(&s,crtc_port(),0x0e,0);
        index=m.crtc_index;
        before=s.owner_map.coverage;
        reads=m.aperture_reads; writes=m.aperture_writes;
        memcpy(latch,m.latch,4);
        native_owner_write(&s,port,0x0f,0);
        assert(s.owner_map.valid && !s.owner_map.loss.reason &&
               s.owner_map.regs->crtc_index==index && m.crtc_index==index);
        native_owner_write(&s,port+1u,0x55,0);
        assert(s.owner_map.valid && pal_vga_owner_map_ready(&s.owner_map) &&
               !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)));
        assert(pal_vdd_page_resolve_native(0xa0,100));
        before=s.owner_map.coverage;
        closes=fence_closes; words=bus_words;
        expect_out_closed=1;
        native_owner_write(&s,port,0xaa0f,1);
        assert(!expect_out_closed && bus_words==words+1 && fence_closes>closes && !s.owner_map.exposed &&
               s.owner_map.valid && !s.owner_map.loss.reason &&
               s.owner_map.regs->crtc_index==index && m.crtc_index==index &&
               !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)) &&
               !memcmp(latch,m.latch,4) && m.aperture_reads==reads && m.aperture_writes==writes);
        assert(pal_vdd_page_resolve_native(0xa0,100));
        m.crtc_index^=1u;
        native_owner_write(&s,port,0x0f,0);
        assert(!s.owner_map.valid && !s.owner_map.exposed &&
               s.owner_map.loss.reason==PAL_VGA_LOSS_CONTRADICTION &&
               !pal_vdd_page_resolve_native(0xa0,100));
    }
    coverage_setup(&s,pages,et);
    port=crtc_port()^0x60u;
    m.misc^=2u;
    native_owner_write(&s,port,0x0f,0);
    assert(!s.owner_map.valid && s.owner_map.loss.reason==PAL_VGA_LOSS_CONTRADICTION);
    coverage_setup(&s,pages,et);
    restricted=*s.owner_map.ops; restricted.inactive_crtc_writes=0;
    s.owner_map.ops=&restricted;
    port=crtc_port()^0x60u;
    native_owner_write(&s,port,0x0f,0);
    assert(!pal_vdd_page_resolve_native(0xa0,100) &&
           pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==
           (0xd8000fUL|((unsigned long)(port&255u)<<8)));
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: inactive CRTC byte and word OUT, both IOAS routes, fenced remap and contradiction refusal");
}

static void coverage_passive_probes(unsigned pages,int et)
{
    SwitchTest s;
    PAL_VgaScratchCoverage before;
    unsigned active,inactive,closes,index;
    unsigned long value,reads,writes;
    rg_u8 latch[4];
    coverage_setup(&s,pages,et);
    active=crtc_port(); inactive=active^0x60u;
    before=s.owner_map.coverage;
    reads=m.aperture_reads; writes=m.aperture_writes;
    index=m.crtc_index;
    memcpy(latch,m.latch,4);
    value=0x12345600UL;
    assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,inactive,&value) &&
           value==0x123456ffUL);
    assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,inactive+1u,&value) &&
           m.crtc_index==index);
    native_owner_write(&s,active,0x22,0);
    m.cr22=1;
    assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,active+1u,&value) &&
           (value&255u)==latch[m.gc[4]&3u]);
    assert(s.owner_map.valid && !s.owner_map.loss.reason &&
           !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)) &&
           !memcmp(latch,m.latch,4) && m.aperture_reads==reads && m.aperture_writes==writes);
    native_owner_write(&s,active,index,0);
    assert(pal_vdd_page_resolve_native(0xa0,100));
    closes=fence_closes;
    assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,inactive,&value) &&
           fence_closes==closes && s.owner_map.valid && s.owner_map.exposed==1UL);
    /* An unknown active CRTC data read is still unqualified. Close
     * all exposed routes and retain the original causal event. */
    native_owner_write(&s,active,0x27,0);
    assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,active+1u,&value));
    assert(!s.owner_map.valid && !s.owner_map.exposed && !s.owner_map.coverage.store &&
           s.owner_map.loss.reason==PAL_VGA_LOSS_EXTENSION &&
           s.owner_map.loss.port==active+1u && s.owner_map.loss.index==0x27u &&
           !s.owner_map.loss.writing);
    assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3cc,&value));
    assert(!pal_vdd_page_resolve_native(0xa0,100) &&
           pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==
               (0xc50027UL|((unsigned long)((active+1u)&255u)<<8)) &&
           route_maps==1);
    /* A changed actual IOAS makes even a previously passive probe
     * unproven. No grant and first reason survives later reads. */
    coverage_setup(&s,pages,et);
    active=crtc_port(); inactive=active^0x60u;
    m.misc^=2u;
    value=0;
    assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,inactive,&value));
    assert(!s.owner_map.valid && s.owner_map.loss.reason==PAL_VGA_LOSS_CONTRADICTION &&
           s.owner_map.loss.port==inactive);
    assert(!pal_vdd_page_resolve_native(0xa0,100) &&
           pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==
               (0xc600ffUL|((unsigned long)(inactive&255u)<<8)) && !route_maps);
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: qualified passive CRTC reads retain provenance, unknown or contradictory read records first cause and refuses page");
}
/* Windows can request any page in the entire VGA reservation, even
 * when only one of the standard hardware windows is decoded. */
static void coverage_inactive_window(unsigned pages,int et)
{
    SwitchTest s;
    PAL_VgaScratchCoverage before;
    PAL_VgaScratchShadow scratch;
    unsigned long reads,writes;
    unsigned maps;
    coverage_setup(&s,pages,et);
    before=s.owner_map.coverage; scratch=s.context.scratch;
    reads=m.aperture_reads; writes=m.aperture_writes;
    assert(pal_vdd_page_resolve_native(0xb8,100));
    assert(s.owner_map.exposed==(1UL<<24) && route_pte[0][24]==0xb8007UL &&
           !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)) &&
           !memcmp(&scratch,&s.context.scratch,sizeof(scratch)) &&
           m.aperture_reads==reads && m.aperture_writes==writes);
    assert(pal_vdd_page_resolve_native(0xa1,100) &&
           !pal_vga_coverage_clean(&s.owner_map.coverage,4096UL));
    /* An inactive page must remain on the exposure ledger, and an
     * unsupported transition must close it before actual OUT. */
    expect_out_closed=1;
    native_owner_write(&s,0x3ce,0x0e06,1);
    assert(!expect_out_closed && !s.owner_map.exposed && !route_pte[0][24]);
    native_owner_write(&s,0x3c4,0x0204,1);
    native_owner_write(&s,0x3ce,0x1005,1);
    native_owner_write(&s,0x3ce,0x0001,1);
    native_owner_write(&s,0x3ce,0x0003,1);
    native_owner_write(&s,0x3ce,0xff08,1);
    before=s.owner_map.coverage;
    assert(pal_vdd_page_resolve_native(0xa0,100) &&
           !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)));
    assert(pal_vdd_page_resolve_native(0xb8,100) &&
           !pal_vga_coverage_clean(&s.owner_map.coverage,0));
    /* Unknown layout is not an empty window. */
    expect_out_closed=1;
    native_owner_write(&s,0x3ce,0x0006,1);
    assert(!expect_out_closed && !s.owner_map.exposed);
    maps=route_maps; before=s.owner_map.coverage;
    assert(!pal_vdd_page_resolve_native(0xb8,100) &&
           pal_vdd_page_route.admission==PAL_VGA_ADMIT_UNPROVEN &&
           route_maps==maps && !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)));
    assert(pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xb8)==0xf80907UL);
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: inactive VGA window maps without VRAM dirt, stays in exposure ledger, unknown transition refuses and reports layout");
}
static void coverage_routed(unsigned pages,int et)
{
    SwitchTest s;
    unsigned long value=0;
    coverage_setup(&s,pages,et);
    native_owner_write(&s,0x3ce,0x0001,1);
    native_owner_write(&s,0x3ce,0x0003,1);
    native_owner_write(&s,0x3ce,0xff08,1);
    native_owner_write(&s,0x3c4,0x0e04,1);
    native_owner_write(&s,0x3ce,0x4005,1);
    assert(pal_vdd_page_resolve_native(0xa1,100));
    /* Bank-zero 86Box IBM aligned vs ET4K packed geometry. */
    assert(pal_vga_coverage_clean(&s.owner_map.coverage,17)==!et &&
           !pal_vga_coverage_clean(&s.owner_map.coverage,et?1024:4096));
    if(et) {
        expect_out_closed=1;
        native_owner_write(&s,0x3cd,0x11,0);
        assert(!expect_out_closed && !s.owner_map.exposed && s.owner_map.coverage.store);
        assert(!pal_vdd_page_resolve_native(0xa1,100) &&
               pal_vdd_page_route.admission==PAL_VGA_ADMIT_UNPROVEN);
    } else {
        /* Contradictory real mapping read after a grant. */
        m.misc^=2;
        assert(pal_win31_vdd_context_port(&s.context,&s.map,100,
                   PAL_WIN31_IO_BYTE_IN,0x3cc,&value));
        assert(!s.owner_map.coverage.store && !s.context.scratch.known);
    }
    coverage_setup(&s,pages,et);
    native_owner_write(&s,0x3ce,0x0001,1);
    native_owner_write(&s,0x3ce,0x0003,1);
    native_owner_write(&s,0x3ce,0xff08,1);
    native_owner_write(&s,0x3c4,0x0204,1);
    native_owner_write(&s,0x3ce,0x1005,1);
    native_owner_write(&s,0x3ce,0x0e06,1);
    assert(pal_vdd_page_resolve_native(0xb8,100));
    assert(!pal_vga_coverage_clean(&s.owner_map.coverage,17) &&
           pal_vga_coverage_clean(&s.owner_map.coverage,4096));
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: qualified bank-zero packed/aligned and odd-even exposure, unsupported bank pre-fenced, contradictory read poisons evidence");
}
/* Physical owner packed write model: linear byte address first,
 * independent of the production per-plane helper. Latches remain
 * arbitrary physical state; do not assume packed read latch routing. */
static void mock_packed_owner_write(unsigned off,rg_u8 value)
{
    rg_offset flat=(rg_offset)(m.bank&15u)*BANK_SIZE+off;
    assert(m.context_et && m.context_pages==4u && (m.seq[4]&14u)==14u &&
           (m.seq[2]&15u)==15u && (m.gc[5]&0x7bu)==0x40u);
    m.plane[flat%4UL][flat/4UL]=value;
    ++m.aperture_writes;
}
static void packed_coverage_setup(SwitchTest *s)
{
    coverage_setup(s,4,1);
    native_owner_write(s,0x3ce,0x0001,1);
    native_owner_write(s,0x3ce,0x0003,1);
    native_owner_write(s,0x3ce,0xff08,1);
    native_owner_write(s,0x3c4,0x0f02,1);
    native_owner_write(s,0x3c4,0x0e04,1);
    native_owner_write(s,0x3ce,0x4005,1);
    assert(s->owner_map.valid && s->owner_map.coverage.store);
}
static void coverage_packed(void)
{
    SwitchTest s;
    unsigned p,b,g;
    rg_offset rows[3]={17UL,5UL*16384UL+16383UL,262143UL};
    rg_offset chosen;
    rg_u8 changed[3][4],latch[4],got;
    unsigned long value;
    packed_coverage_setup(&s);
    assert(s.context.scratch.address==17 && pal_vdd_page_resolve_native(0xa0,100));
    assert(!s.context.scratch.known && !pal_vga_coverage_clean(&s.owner_map.coverage,17));
    /* Change ONLY the read selector. A writable exposure must not
     * consume canonical rows in the read segment. */
    native_owner_write(&s,0x3cd,0xe0,0);
    assert(s.owner_map.coverage.store && pal_vga_coverage_clean(&s.owner_map.coverage,14UL*16384UL));
    for(p=0;p<4u;++p) mock_packed_owner_write(17u*4u+p,changed[0][p]=(rg_u8)(0x26u+p));
    native_owner_write(&s,0x3cd,0xe5,0);
    assert(!pal_vga_coverage_clean(&s.owner_map.coverage,5UL*16384UL) &&
           pal_vga_coverage_clean(&s.owner_map.coverage,5UL*16384UL+4096UL) &&
           pal_vga_coverage_clean(&s.owner_map.coverage,14UL*16384UL));
    assert(pal_vdd_page_resolve_native(0xaf,100));
    for(p=0;p<4u;++p) mock_packed_owner_write(0xfffcu+p,changed[1][p]=(rg_u8)(0x9au+p));
    native_owner_write(&s,0x3cd,0x2f,0);
    assert(!pal_vga_coverage_clean(&s.owner_map.coverage,262143UL) &&
           !pal_vga_coverage_clean(&s.owner_map.coverage,15UL*16384UL) &&
           !pal_vga_coverage_clean(&s.owner_map.coverage,rows[1]) &&
           pal_vga_coverage_clean(&s.owner_map.coverage,2UL*16384UL) &&
           pal_vga_coverage_clean(&s.owner_map.coverage,262143UL-4096UL));
    for(p=0;p<4u;++p) {
        mock_packed_owner_write(0xfffcu+p,changed[2][p]=(rg_u8)(0xd5u+p));
        m.latch[p]=latch[p]=(rg_u8)(0x3eu+41u*p);
    }
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    chosen=clients[0].image.scratch_address;
    assert(chosen==262143UL-4096UL && clients[0].extra.bank==0x2f &&
           clients[0].image.valid && !memcmp(clients[0].image.latches.bytes,latch,4));
    for(b=0;b<3u;++b) for(p=0;p<4u;++p) {
        assert(clients[0].image.store->read(clients[0].image.store->cookie,
                   p*262144UL+rows[b],&got,1) && got==changed[b][p]);
    }
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    assert(m.bank==0x2f && s.owner_map.valid && s.owner_map.exposed==0 &&
           s.context.scratch.address==chosen && s.context.scratch.known==15 &&
           !memcmp(m.latch,latch,4));
    for(b=0;b<3u;++b) for(p=0;p<4u;++p) assert(m.plane[p][rows[b]]==changed[b][p]);
    puts("PASS: qualified nonzero packed physical owner banks, independent read/write coverage, untouched scratch and exact high-bank VRAM/latch roundtrip");
    /* All 16 packed page exposures in bank 15 would consume the
     * final FOUR clean canonical groups collectively. Predict the
     * union, fence before OUT, and admit only the still-safe blocks. */
    packed_coverage_setup(&s);
    for(p=0;p<16u;++p) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
    for(b=1;b<15u;++b) native_owner_write(&s,0x3cd,(((b+1u)&15u)<<4)|b,0);
    expect_out_closed=1;
    native_owner_write(&s,0x3cd,0x0f,0);
    assert(!expect_out_closed && !s.owner_map.exposed && s.owner_map.coverage.store);
    for(g=0;g<64u;++g) assert(pal_vga_coverage_clean(&s.owner_map.coverage,g*4096UL)==(g>=60u));
    for(p=0;p<12u;++p) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
    {
        unsigned maps=route_maps,closes=fence_closes;
        PAL_VgaScratchCoverage before=s.owner_map.coverage;
        native_owner_write(&s,0x3cd,0xef,0); /* read selector only */
        assert(fence_closes==closes && !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)));
        assert(!pal_vdd_page_resolve_native(0xac,100) &&
               pal_vdd_page_route.admission==PAL_VGA_ADMIT_MEDIATE && route_maps==maps &&
               !route_pte[0][12] && pal_vga_coverage_clean(&s.owner_map.coverage,262143UL) &&
               !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)));
    }
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    assert(clients[0].image.scratch_address==262143UL && clients[0].image.valid);
    puts("PASS: packed last-bank collective coverage fences before OUT and denies only last clean group, read-bank fast path preserved");
    /* Unsupported pipeline change closes the physical pages. An
     * actual page attempt during that pipeline is refused. */
    packed_coverage_setup(&s); native_owner_write(&s,0x3cd,0xfe,0);
    assert(pal_vdd_page_resolve_native(0xa0,100) && s.owner_map.coverage.store);
    expect_out_closed=1;
    native_owner_write(&s,0x3ce,0x7f08,1);
    assert(!expect_out_closed && s.owner_map.coverage.store && !s.owner_map.exposed);
    assert(!pal_vdd_page_resolve_native(0xa0,100) &&
           pal_vdd_page_route.admission==PAL_VGA_ADMIT_UNPROVEN &&
           s.owner_map.coverage.store && !s.owner_map.exposed);
    /* Direct observed bank read inconsistent with prior shadow.
     * Historical evidence is lost and existing mappings fenced. */
    packed_coverage_setup(&s); native_owner_write(&s,0x3cd,0x1f,0);
    assert(pal_vdd_page_resolve_native(0xa0,100) && s.owner_map.coverage.store);
    m.bank=0x2f; value=0;
    assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3cd,&value));
    assert(!s.owner_map.coverage.store && !s.context.scratch.known &&
           !s.owner_map.exposed && !route_pte[0][0]);
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: unqualified packed pipeline refuses page, contradictory bank observation still loses provenance and closes mappings");
}
/* Shared preview must guard standard-register layout changes just
 * like bank changes, even when each candidate block is qualified. */
static void coverage_standard_exhaustion(void)
{
    SwitchTest s;
    unsigned p,closes;
    packed_coverage_setup(&s);
    native_owner_write(&s,0x3c4,0x0604,1);
    native_owner_write(&s,0x3cd,0x11,0);
    for(p=0;p<16u;++p) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
    native_owner_write(&s,0x3cd,0x22,0);
    native_owner_write(&s,0x3cd,0x33,0);
    expect_out_closed=1;
    native_owner_write(&s,0x3cd,0,0);
    assert(!expect_out_closed && !s.owner_map.exposed);
    for(p=0;p<15u;++p) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
    closes=fence_closes;
    native_owner_write(&s,0x3c4,0x0e04,1);
    assert(fence_closes==closes && pal_vdd_page_resolve_native(0xaf,100));
    assert(pal_vga_coverage_clean(&s.owner_map.coverage,65535UL));
    native_owner_write(&s,0x3c4,4,0);
    {
        PAL_VgaScratchCoverage before=s.owner_map.coverage;
        unsigned long io_before=m.io_count,active=s.owner_map.exposed;
        assert(pal_vga_owner_map_needs_fence(&s.owner_map,&s.context.access,&s.context.scratch,0x3c5,1,6) &&
               s.owner_map.regs->seq[4]==0x0e && s.owner_map.exposed==active &&
               m.io_count==io_before && !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)));
    }
    expect_out_closed=1;
    native_owner_write(&s,0x3c5,6,0);
    assert(!expect_out_closed && fence_closes==closes+2u && !s.owner_map.exposed &&
           s.owner_map.regs->seq[4]==6 && pal_vga_coverage_clean(&s.owner_map.coverage,65535UL));
    assert(!pal_vdd_page_resolve_native(0xaf,100) &&
           pal_vdd_page_route.admission==PAL_VGA_ADMIT_MEDIATE &&
           pal_vga_coverage_clean(&s.owner_map.coverage,65535UL));
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: qualified standard mapping change consuming final group fences before scalar OUT");
}
static void packed_near_exhaustion(SwitchTest *s)
{
    unsigned p,b;
    packed_coverage_setup(s);
    for(p=0;p<16u;++p) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
    for(b=1;b<15u;++b) native_owner_write(s,0x3cd,b,0);
    assert(s->owner_map.exposed==0xffffUL && m.bank==14 &&
           pal_vga_coverage_clean(&s->owner_map.coverage,262143UL));
}
static void coverage_readback_admission(void)
{
    SwitchTest s;
    PAL_VgaScratchCoverage before;
    unsigned closes,words;
    unsigned long acc,ports,mem;
    packed_near_exhaustion(&s);
    before=s.owner_map.coverage; closes=fence_closes; mem=m.aperture_writes;
    ports=m.io_count;
    assert(pal_vga_owner_map_needs_fence(&s.owner_map,&s.context.access,&s.context.scratch,0x3cd,1,15) &&
           !pal_vga_owner_map_needs_fence(&s.owner_map,&s.context.access,&s.context.scratch,0x3cd,1,14) &&
           s.et_owner.regs.bank==14 && s.owner_map.exposed==0xffffUL &&
           m.io_count==ports && s.owner_map.coverage.store==before.store &&
           !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)));
    /* Requested safe selection, actual unexpected but readable
     * last bank. No guest memory access can interleave callback.
     * Post-OUT fence preserves the old coverage, no new rows marked. */
    m.force_bank=1; m.force_bank_value=15; expect_out_open=1;
    native_owner_write(&s,0x3cd,14,0);
    assert(!expect_out_open && m.bank==15 && fence_closes==closes+2u &&
           !s.owner_map.exposed && !route_pte[0][0] && s.owner_map.coverage.store==before.store &&
           !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)) &&
           s.et_owner.regs.bank==15 && m.aperture_writes==mem);
    /* A failed post-OUT fence is terminal: the actual write did
     * happen but no guest continuation or successful grant. */
    packed_near_exhaustion(&s);
    m.force_bank=1; m.force_bank_value=15; expect_out_open=1;
    fence_badlow=1; acc=14;
    assert(!pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_OUT,0x3cd,&acc) &&
           !expect_out_open && m.bank==15 && s.bus.phase==PAL_VDD_BUS_FAULT &&
           !s.owner_map.coverage.store && !s.context.scratch.known &&
           !pal_vdd_page_resolve_native(0xa0,100));
    /* In contrast failure prior to a predicted unsafe bank OUT
     * must not perform the OUT at all. */
    packed_near_exhaustion(&s); fence_fail=100; acc=15;
    ports=m.io_count; words=bus_words;
    assert(!pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_OUT,0x3cd,&acc) &&
           m.bank==14 && m.io_count==ports && bus_words==words &&
           s.bus.phase==PAL_VDD_BUS_FAULT);
    /* Unexpected configuration change is not a recoverable
     * difference in row projection. Fault its evidence and close. */
    coverage_setup(&s,1,0); assert(pal_vdd_page_resolve_native(0xa0,100));
    closes=fence_closes; m.force_clock=1; expect_out_open=1;
    native_owner_write(&s,0x3c4,((unsigned long)(m.seq[1]|0x20u)<<8)|1u,1);
    assert(!expect_out_open && fence_closes==closes+2u && !s.owner_map.exposed &&
           s.owner_map.config==PAL_VGA_CONFIG_BLOCKED && !s.owner_map.coverage.store &&
           !pal_vdd_page_resolve_native(0xa0,100) && pal_vdd_page_route.admission==PAL_VGA_ADMIT_BLOCKED &&
           pal_win31_vdd_page_diagnostic(&pal_vdd_page_route,0xa0)==0x7503u);
    coverage_setup(&s,1,0); route_fail=1;
    assert(!pal_vdd_page_resolve_native(0xa0,100) &&
           pal_vdd_page_route.admission==PAL_VGA_ADMIT_DIRECT && pal_vdd_page_route.failed &&
           s.map.phase==RG_MAP_FAULT && s.bus.phase==PAL_VDD_BUS_FAULT &&
           !s.owner_map.coverage.store && !s.context.scratch.known);
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: post-OUT actual reach rechecked before continuation, pre/post fence failures terminal, attempted direct map marks conservatively");
}
/* Ordinary layout transitions: retain immutable previous backing and
 * dirty rows while closing current V86 exposures. No renderer, fake
 * close callback, new owner, or native register inventory inferred. */
static void coverage_mode_transition(unsigned pages,int et)
{
    SwitchTest s;
    rg_offset row=4096UL+6UL;
    rg_u8 changed[4],second[4],latch[4];
    unsigned i,closes,words;
    unsigned long acc,ports;
    coverage_setup(&s,pages,et);
    native_owner_write(&s,0x3ce,0x0001,1);
    native_owner_write(&s,0x3ce,0x0003,1);
    native_owner_write(&s,0x3ce,0xff08,1);
    assert(pal_vdd_page_resolve_native(0xa0,100));
    for(i=0;i<4u;++i) m.plane[i][17]=changed[i]=(rg_u8)(0x21u+7u*i);
    closes=fence_closes;
    /* Both mappings still decode A000; no slow fence is necessary. */
    native_owner_write(&s,0x3c4,0x0e04,1);
    native_owner_write(&s,0x3ce,0x4005,1);
    assert(fence_closes==closes && route_pte[0][0]==0xa0007UL);
    if(et) {
        /* Known bank-zero route stays mapped; ordinary palette/GC
         * reads do not become fence operations. */
        native_owner_write(&s,0x3cd,0,0);
        assert(fence_closes==closes);
    }
    /* Ordinary odd/even layout selection temporarily cannot decode
     * the still-writable A000 page; the fence precedes the word OUT. */
    expect_out_closed=1;
    native_owner_write(&s,0x3ce,0x0e06,1);
    assert(!expect_out_closed && fence_closes==closes+2u && !s.owner_map.exposed &&
           s.owner_map.valid && s.owner_map.ever_exposed && s.owner_map.coverage.store &&
           !pal_vga_coverage_clean(&s.owner_map.coverage,17) &&
           pal_vga_coverage_clean(&s.owner_map.coverage,4096) &&
           rg_video_map_physical(&s.map,s.vm[0].ref));
    /* Intermediate states have no direct pages. Program remaining
     * fields as real byte/word I/O operations, then fault in B900. */
    native_owner_write(&s,0x3c4,0x0204,1);
    native_owner_write(&s,0x3ce,0x1005,1);
    assert(fence_closes==closes+2u && s.owner_map.coverage.store && !s.owner_map.exposed);
    assert(pal_vdd_page_resolve_native(0xb9,100));
    assert(route_maps==2 && route_pte[0][0x19]==0xb9007UL && !route_pte[0][0] &&
           !pal_vga_coverage_clean(&s.owner_map.coverage,17) &&
           !pal_vga_coverage_clean(&s.owner_map.coverage,row) &&
           pal_vga_coverage_clean(&s.owner_map.coverage,8192));
    for(i=0;i<4u;++i) {
        m.plane[i][row]=second[i]=(rg_u8)(0x71u+11u*i);
        m.latch[i]=latch[i]=(rg_u8)(0x3bu+37u*i);
    }
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    assert(clients[0].image.valid && !memcmp(clients[0].image.latches.bytes,latch,4u));
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    assert(s.owner_map.valid && !s.owner_map.exposed && !s.owner_map.ever_exposed &&
           s.context.scratch.known==15u && !memcmp(m.latch,latch,4u));
    for(i=0;i<4u;++i) assert(m.plane[i][17]==changed[i] && m.plane[i][row]==second[i]);
    puts("PASS: ordinary layout transition fences obsolete pages before OUT, retains old dirty rows, remaps new aperture and captures/restores exact VRAM/latches");
    /* Byte-data form uses actual tracked index. Unsuccessful complete
     * low-alias readback must stop BEFORE the requested OUT. */
    coverage_setup(&s,pages,et); assert(pal_vdd_page_resolve_native(0xa0,100));
    native_owner_write(&s,0x3ce,6,0);
    fence_badlow=1; ports=m.io_count; words=bus_words; acc=0x1234000eUL;
    assert(!pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_OUT,0x3cf,&acc));
    assert(m.io_count==ports && bus_words==words && m.gc[6]==5u && s.bus.phase==PAL_VDD_BUS_FAULT &&
           !s.context.port_busy && !s.owner_map.coverage.store && !s.context.scratch.known);
    assert(!pal_vdd_page_resolve_native(0xb8,100));
    /* Actual VMM modify failure, including possible partial closure,
     * also stops before a word OUT and cannot launder the ledger. */
    coverage_setup(&s,pages,et); assert(pal_vdd_page_resolve_native(0xa0,100));
    fence_fail=100; ports=m.io_count; words=bus_words; acc=0x0e06;
    assert(!pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_WORD_OUT,0x3ce,&acc));
    assert(m.io_count==ports && bus_words==words && m.gc[6]==5u && s.bus.phase==PAL_VDD_BUS_FAULT && !s.owner_map.coverage.store);
    /* Once there has been any exposure, a contradictory observed
     * register after closing pages must not salvage old evidence. */
    coverage_setup(&s,pages,et); assert(pal_vdd_page_resolve_native(0xa0,100));
    native_owner_write(&s,0x3ce,6,0); expect_out_closed=1;
    native_owner_write(&s,0x3cf,0x0e,0);
    assert(!expect_out_closed && s.owner_map.coverage.store && !s.owner_map.exposed);
    m.misc^=2; acc=0;
    assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3cc,&acc));
    assert(!s.owner_map.coverage.store && !s.context.scratch.known);
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: transition fence failures suppress actual OUT; scalar data path, contradictory observation and partial mapping cannot regain provenance");
}
/* Recheck only in a profile with no unknown extension state,
 * after blanked synchronous reset. Exact real-shaped fences on entry
 * and release; no aperture, hidden register or data-write probe. */
static void blank_owner(SwitchTest *s)
{
    native_owner_write(s,0x3c4,((unsigned long)(m.seq[1]|0x20u)<<8)|1u,1);
}
static void coverage_reset_recheck(void)
{
    SwitchTest s;
    rg_u8 changed[4],second[4],latch[4],rgb[3];
    rg_offset row=4096UL+8UL;
    unsigned i,closes,words,ci,gi,dacpos,ac;
    unsigned long acc,reads,writes,data;
    coverage_setup(&s,1,0);
    assert(pal_vdd_page_resolve_native(0xa0,100));
    blank_owner(&s);
    /* Keep an incomplete AC data phase and buffered DAC triplet.
     * The refresh itself must not normalize either. */
    acc=0;
    assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3da,&acc));
    native_owner_write(&s,0x3c0,0x13,0);
    native_owner_write(&s,0x3c8,77,0);
    native_owner_write(&s,0x3c9,11,0);
    native_owner_write(&s,0x3c9,22,0);
    for(i=0;i<4u;++i) {
        m.plane[i][17]=changed[i]=(rg_u8)(0x12u+i*31u);
        m.latch[i]=latch[i]=(rg_u8)(0x91u+i*13u);
    }
    dacpos=m.dac_pos; ac=m.ac_data; memcpy(rgb,m.rgb,3u);
    reads=m.aperture_reads; writes=m.aperture_writes; closes=fence_closes;
    expect_out_closed=1;
    native_owner_write(&s,0x3c4,0x0100,1);
    assert(!expect_out_closed && fence_closes==closes+2u && !s.owner_map.exposed &&
           s.owner_map.config==PAL_VGA_CONFIG_RESET && s.owner_map.valid &&
           !pal_vga_owner_map_ready(&s.owner_map) && s.owner_map.coverage.store &&
           !pal_vga_coverage_clean(&s.owner_map.coverage,17) &&
           pal_vga_coverage_clean(&s.owner_map.coverage,row));
    /* Ordinary Misc/clock and mapping reprogramming while closed.
     * Host exercises a clock bit; not new physical timing approval. */
    native_owner_write(&s,0x3c2,m.misc^4u,0);
    native_owner_write(&s,0x3c4,((unsigned long)(m.seq[1]^1u)<<8)|1u,1);
    native_owner_write(&s,0x3c4,0x0204,1);
    native_owner_write(&s,0x3ce,0x0001,1);
    native_owner_write(&s,0x3ce,0x0003,1);
    native_owner_write(&s,0x3ce,0xff08,1);
    native_owner_write(&s,0x3ce,0x1005,1);
    assert(fence_closes==closes+2u && s.owner_map.config==PAL_VGA_CONFIG_RESET &&
           s.owner_map.regs->gc[6]==5u && !s.owner_map.exposed);
    /* Prove the fresh GC read wins over the stale shadow. */
    m.reset_map_change=1;
    ci=m.crtc_index; gi=m.gc_index; data=m.data_writes; words=bus_words;
    expect_out_closed=1;
    native_owner_write(&s,0x3c4,0x0300,1);
    m.reset_map_change=0;
    assert(!expect_out_closed && fence_closes==closes+4u && bus_words==words+1 &&
           m.data_writes==data+1 && s.owner_map.config==PAL_VGA_CONFIG_STABLE &&
           s.owner_map.valid && s.owner_map.coverage.store && !s.owner_map.exposed &&
           s.owner_map.regs->misc==m.misc && !memcmp(s.owner_map.regs->seq,m.seq,5u) &&
           !memcmp(s.owner_map.regs->gc,m.gc,9u) &&
           s.owner_map.regs->gc[6]==0x0e && m.gc_index==gi && m.crtc_index==ci &&
           m.seq_index==0 && s.owner_map.regs->seq_index==0);
    assert(m.aperture_reads==reads && m.aperture_writes==writes &&
           !memcmp(m.latch,latch,4u) && m.dac_pos==dacpos && m.ac_data==ac &&
           !memcmp(m.rgb,rgb,3u) && s.context.access.dac_component==2 &&
           s.context.access.attr_data && s.context.access.attr_index==0x13);
    assert(pal_vdd_page_resolve_native(0xb9,100) && route_maps==2 &&
           !route_pte[0][0] && route_pte[0][0x19]==0xb9007UL &&
           !pal_vga_coverage_clean(&s.owner_map.coverage,17) &&
           !pal_vga_coverage_clean(&s.owner_map.coverage,row));
    for(i=0;i<4u;++i) m.plane[i][row]=second[i]=(rg_u8)(0xc1u+i*7u);
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    assert(s.owner_map.valid && s.owner_map.config==PAL_VGA_CONFIG_STABLE &&
           !s.owner_map.ever_exposed && !memcmp(m.latch,latch,4u) &&
           m.dac_pos==dacpos && m.ac_data==ac);
    for(i=0;i<4u;++i) assert(m.plane[i][17]==changed[i] && m.plane[i][row]==second[i]);
    native_owner_write(&s,0x3c9,33,0);
    native_owner_write(&s,0x3c0,7,0);
    assert(m.dac[77u*3u]==11 && m.dac[77u*3u+1u]==22 &&
           m.dac[77u*3u+2u]==33 && m.attr[0x13]==7 && !m.ac_data);
    puts("PASS: blanked synchronous reset fences entry/release, selector-preserving fresh mapping readback, preserved history, exact VRAM/latches and AC/DAC continuation");
    /* Scalar reset data OUTs with no previous exposure. Only the
     * reset events need closure, not an ordinary blank-bit change. */
    coverage_setup(&s,1,0); closes=fence_closes; blank_owner(&s);
    assert(fence_closes==closes);
    native_owner_write(&s,0x3c4,0,0);
    native_owner_write(&s,0x3c5,1,0);
    native_owner_write(&s,0x3c5,3,0);
    assert(s.owner_map.config==PAL_VGA_CONFIG_STABLE && s.context.scratch.known==15u &&
           fence_closes==closes+4u && pal_vdd_page_resolve_native(0xa0,100));
    /* A failed entry must suppress OUT even with no old exposure. */
    coverage_setup(&s,1,0); blank_owner(&s);
    fence_fail=100; acc=0x0100; data=m.io_count; words=bus_words;
    assert(!pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_WORD_OUT,0x3c4,&acc) &&
           m.io_count==data && bus_words==words && m.seq[0]==3 && s.bus.phase==PAL_VDD_BUS_FAULT);
    /* A new failed closure at release likewise stops before OUT. */
    coverage_setup(&s,1,0); blank_owner(&s);
    native_owner_write(&s,0x3c4,0x0100,1);
    native_owner_write(&s,0x3c4,0,0);
    fence_badlow=1; acc=3; data=m.io_count;
    assert(!pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_OUT,0x3c5,&acc) &&
           m.io_count==data && m.seq[0]==1 && s.bus.phase==PAL_VDD_BUS_FAULT);
    /* Fresh readback failure after actual release attempts selector
     * restoration, then faults rather than completing the trap. */
    coverage_setup(&s,1,0); blank_owner(&s);
    assert(pal_vdd_page_resolve_native(0xa0,100));
    native_owner_write(&s,0x3c4,0x0100,1);
    native_owner_write(&s,0x3ce,6,0);
    m.drop_gc_select=1; acc=0x0300; data=m.data_writes; reads=m.aperture_reads; writes=m.aperture_writes;
    assert(!pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_WORD_OUT,0x3c4,&acc) &&
           m.seq[0]==3 && m.seq_index==0 && m.gc_index==6 && m.data_writes==data+1 &&
           m.aperture_reads==reads && m.aperture_writes==writes &&
           s.bus.phase==PAL_VDD_BUS_FAULT && !s.context.port_busy &&
           !s.owner_map.coverage.store && !s.context.scratch.known);
    assert(!pal_vdd_page_resolve_native(0xa0,100));
    puts("PASS: reset release rechecks fresh low alias, failed closure suppresses OUT and failed selector refresh restores selector then faults");
    /* Pending/blocked configuration must gate both mapping and
     * capture, even with no historical exposure or known scratch. */
    coverage_setup(&s,1,0); blank_owner(&s);
    native_owner_write(&s,0x3c4,0x0100,1);
    assert(s.context.scratch.known==15 &&
           pal_vga_owner_map_expose(&s.owner_map,0xa0000UL,&s.context.scratch)==PAL_VGA_ADMIT_BLOCKED &&
           !s.owner_map.exposed && !s.owner_map.ever_exposed && s.context.scratch.known==15 &&
           !pal_vdd_page_resolve_native(0xa0,100) &&
           pal_vdd_page_route.failed && !route_maps && s.owner_map.coverage.store);
    coverage_setup(&s,1,0); blank_owner(&s);
    native_owner_write(&s,0x3c4,0x0100,1);
    reads=m.aperture_reads; writes=m.aperture_writes;
    assert(s.context.scratch.known==15 && switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED &&
           !switch_deliver(&s) && m.aperture_reads==reads && m.aperture_writes==writes &&
           !clients[0].image.valid && s.map.phase==RG_MAP_FAULT);
    coverage_setup(&s,1,0); blank_owner(&s);
    native_owner_write(&s,0x3c4,0x0100,1);
    m.drop_reset_release=1;
    native_owner_write(&s,0x3c4,0x0300,1);
    assert(m.seq[0]==1 && s.owner_map.config==PAL_VGA_CONFIG_BLOCKED &&
           !pal_vdd_page_resolve_native(0xa0,100) && !route_maps);
    /* Unblanked entry or asynchronous reset is not certified. */
    coverage_setup(&s,1,0);
    native_owner_write(&s,0x3c4,((unsigned long)(m.seq[1]&~0x20u)<<8)|1u,1);
    native_owner_write(&s,0x3c4,0x0100,1);
    native_owner_write(&s,0x3c4,0x0300,1);
    assert(s.owner_map.config==PAL_VGA_CONFIG_BLOCKED && !pal_vdd_page_resolve_native(0xa0,100));
    coverage_setup(&s,1,0); blank_owner(&s);
    native_owner_write(&s,0x3c4,0x0000,1);
    native_owner_write(&s,0x3c4,0x0300,1);
    assert(s.owner_map.config==PAL_VGA_CONFIG_BLOCKED && !pal_vdd_page_resolve_native(0xa0,100));
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: pending reset and unqualified reset forms cannot map or capture, dropped release cannot requalify, even when scratch was known");
}

static void coverage_owner_key(void)
{
    SwitchTest s;
    PAL_VgaScratchCoverage before;
    unsigned mode,keys,i,ports;
    unsigned long value,reads,writes;
    for(i=0;i<4;++i) {
        coverage_setup(&s,4,1);
        m.owner_key_test=1;
        m.misc=(rg_u8)(0x66u|(i&1u)); s.owner_map.regs->misc=m.misc;
        mode=crtc_port()+4u; keys=m.key_count;
        if(i&1u) assert(pal_vdd_page_resolve_native(0xa0,100));
        before=s.owner_map.coverage;
        reads=m.aperture_reads; writes=m.aperture_writes;
        expect_out_closed=1;
        native_owner_write(&s,0x3bf,3,0);
        assert(!expect_out_closed && m.key==2 && !s.owner_map.exposed &&
               s.owner_map.valid && s.owner_map.config==PAL_VGA_CONFIG_SEQUENCE &&
               pal_vga_owner_map_preview(&s.owner_map,0xa0000UL,&s.context.scratch)==PAL_VGA_ADMIT_BLOCKED &&
               !pal_vga_owner_byte_ready(&s.owner_map,0xa0000UL,0));
        if(i>=2) {
            value=0xaabbcc00UL; ports=bus_ports;
            assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3cc,&value));
            assert(value==(0xaabbcc00UL|m.misc) && bus_ports==ports+1 &&
                   s.owner_map.valid && !s.owner_map.exposed && m.key==2 &&
                   s.owner_map.config==PAL_VGA_CONFIG_SEQUENCE &&
                   pal_vga_owner_map_preview(&s.owner_map,0xa0000UL,&s.context.scratch)==PAL_VGA_ADMIT_BLOCKED &&
                   !pal_vga_owner_byte_ready(&s.owner_map,0xa0000UL,0));
        }
        native_owner_write(&s,mode,0xa0,0);
        assert(m.key==1 && m.key_count==keys+1 && s.owner_map.valid &&
               pal_vga_owner_map_ready(&s.owner_map) && !s.owner_map.exposed &&
               !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)) &&
               m.aperture_reads==reads && m.aperture_writes==writes);
        assert(pal_vdd_page_resolve_native(0xa0,100) && route_maps==1+(i&1u));
    }
    coverage_setup(&s,4,1); m.owner_key_test=1;
    native_owner_write(&s,0x3bf,3,0);
    assert(!pal_vdd_page_resolve_native(0xa0,100) && !route_maps &&
           pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==0x7fa003UL);
    coverage_setup(&s,4,1); m.owner_key_test=1; value=0;
    native_owner_write(&s,0x3bf,3,0);
    assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3cc,&value));
    assert(!pal_vdd_page_resolve_native(0xa0,100) && !route_maps &&
           pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==(0x7fa000UL|m.misc));
    for(i=0;i<11;++i) {
        coverage_setup(&s,4,1); m.owner_key_test=1;
        mode=crtc_port()+4u; value=0;
        if(i!=6) native_owner_write(&s,0x3bf,i==5?1:3,0);
        if(i==0) mode^=0x60u;
        if(i==1) m.bank^=1u;
        if(i==2) m.misc^=2u;
        if(i==3) m.misc^=2u;
        if(i==3 || i>=7) {
            assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,
                                              i==8?0x3c4:0x3cc,&value));
            if(i==7) assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3cc,&value));
            if(i==9) m.bank^=1u;
            if(i==10) mode^=0x60u;
        }
        native_owner_write(&s,mode,i==4?0x29:0xa0,0);
        assert(!s.owner_map.valid &&
               s.owner_map.loss.reason==(i==5 || i==6?PAL_VGA_LOSS_EXTENSION:PAL_VGA_LOSS_SEQUENCE) &&
               !pal_vdd_page_resolve_native(0xa0,100) && !route_maps);
        if(i==3) assert(pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==
                        (0xc9cc00UL|m.misc));
    }
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: ET4000 KEY allows one matching Misc IN, rejects repeated, unrelated and contradictory reads");
    puts("PASS: physical ET4000 KEY re-enable fenced through checked completion, partial and contradicted sequences refused");
}

static void coverage_inventory_reads(void)
{
    SwitchTest s;
    PAL_VgaScratchCoverage before;
    ET4K_ExtRegisters saved;
    unsigned i,j,port,index,closes,ports;
    unsigned long value,reads,writes;
    rg_u8 expected,latch[4];
    for(i=0;i<2;++i) {
        coverage_setup(&s,4,1);
        m.owner_key_test=1;
        m.misc=(rg_u8)(0x66u|i); s.owner_map.regs->misc=m.misc;
        native_owner_write(&s,0x3bf,3,0);
        value=0;
        assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3cc,&value));
        native_owner_write(&s,crtc_port()+4u,0xa0,0);
        saved=s.et_owner.regs;
        reads=m.aperture_reads; writes=m.aperture_writes;
        memcpy(latch,m.latch,4);
        for(j=0;j<16;++j) {
            if(j==8) assert(pal_vdd_page_resolve_native(0xa0,100));
            before=s.owner_map.coverage;
            closes=fence_closes;
            index=j%8;
            expected=index<6?saved.crtc32_37[index]:saved.seq6_7[index-6];
            port=index<6?crtc_port():0x3c4u;
            if(index<6) index+=0x32u;
            native_owner_write(&s,port,index,0);
            ports=bus_ports; value=0xdeadbe00UL;
            assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,port+1u,&value));
            assert(value==(0xdeadbe00UL|expected) && bus_ports==ports+3 &&
                   s.owner_map.valid && !s.owner_map.loss.reason && fence_closes==closes &&
                   s.owner_map.exposed==(j>=8?1UL:0UL) &&
                   (port==0x3c4u?m.seq_index:m.crtc_index)==index &&
                   !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)) &&
                   !memcmp(latch,m.latch,4) && m.aperture_reads==reads && m.aperture_writes==writes &&
                   !memcmp(&saved,&s.et_owner.regs,sizeof(saved)));
        }
    }
    /* Original C5 remains for unrecognized registers and base VGA.
     * A known field with a stale byte, selector or Misc reports C6. */
    for(i=0;i<6;++i) {
        coverage_setup(&s,i==5?1:4,i!=5);
        assert(pal_vdd_page_resolve_native(0xa0,100));
        port=i==3?0x3c4u:crtc_port();
        index=i==3?7u:i==4?0x38u:0x34u;
        native_owner_write(&s,port,index,0);
        if(i==0) m.crtc[index]^=1u;
        if(i==1) { m.crtc[0x35]=m.crtc[index]; m.crtc_index=0x35; }
        if(i==2) m.misc^=2u;
        if(i==3) m.seq[index]^=1u;
        value=0;
        assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,port+1u,&value));
        assert(!s.owner_map.valid && !s.owner_map.exposed && !s.owner_map.coverage.store &&
               !pal_vdd_page_resolve_native(0xa0,100) && route_maps==1 &&
               pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==
                  ((i<4?0xc60000UL:0xc50000UL)|(((port+1u)&255u)<<8)|index));
    }
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: ET4000 CR32-37 and SR06-07 read inventory after KEY, before and after A000 exposure");
    puts("PASS: contradicted extension data, selector and Misc close pages, unsupported registers and base VGA refuse");
}

static void coverage_control_write(void)
{
    SwitchTest s;
    unsigned i,port,words;
    unsigned long data,reads,writes,acc;
    PAL_VgaScratchCoverage before;
    rg_u8 prior,request;
    for(i=0;i<11u;++i) {
        coverage_setup(&s,4,1); blank_owner(&s);
        m.allow_owner_ext=1;
        m.misc=(rg_u8)(0x66u|(i&1u)); s.owner_map.regs->misc=m.misc;
        port=crtc_port();
        prior=(rg_u8)(i==6?0x10u:0x08u);
        m.crtc[0x34]=s.et_owner.regs.crtc32_37[2]=prior;
        m.owner_key_test=1;
        native_owner_write(&s,0x3bf,3,0);
        acc=0;
        assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3cc,&acc));
        native_owner_write(&s,port+4u,0xa0,0);
        native_owner_write(&s,port,0x34,0);
        assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,port+1u,&acc));
        assert(acc==prior && s.owner_map.valid);
        if(i!=0 && i!=9) assert(pal_vdd_page_resolve_native(0xa0,100));
        before=s.owner_map.coverage;
        data=m.data_writes; words=bus_words;
        reads=m.aperture_reads; writes=m.aperture_writes;
        request=(rg_u8)(i==3?0x0au:i==4?0x0cu:prior);
        if(i==5) m.bank^=1u;
        if(i==7) m.misc^=2u;
        if(i==8) {
            fence_badlow=1; acc=0x0834;
            assert(!pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_WORD_OUT,port,&acc));
            assert(bus_words==words && m.data_writes==data);
            continue;
        }
        if(i==9) s.owner_map.config=PAL_VGA_CONFIG_BLOCKED;
        if(i==10) m.corrupt_control=1;
        expect_out_closed=1;
        if(i&1u) native_owner_write(&s,port,((unsigned long)request<<8)|0x34u,1);
        else native_owner_write(&s,port+1u,request,0);
        assert(!expect_out_closed && !s.owner_map.exposed && m.data_writes==data+1 &&
               m.crtc[0x34]==(request^m.corrupt_control) && s.et_owner.regs.crtc32_37[2]==prior &&
               m.aperture_reads==reads && m.aperture_writes==writes);
        if(i<3) {
            assert(s.owner_map.valid && pal_vga_owner_map_ready(&s.owner_map) &&
                   !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)) &&
                   pal_vdd_page_resolve_native(0xa0,100));
        } else if(i==9) {
            assert(!pal_vga_owner_map_ready(&s.owner_map) && !pal_vdd_page_resolve_native(0xa0,100));
        } else {
            assert(!s.owner_map.valid && !s.owner_map.coverage.store &&
                   !pal_vdd_page_resolve_native(0xa0,100));
            if(i==5 || i==7 || i==10)
                assert(s.owner_map.loss.reason==PAL_VGA_LOSS_CONTRADICTION);
            else assert(pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==
                        (0xb40000UL|((unsigned long)request<<8)|prior));
        }
    }
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: CR34 identical byte and word OUT verified after closure, no replay or aperture access");
    puts("PASS: CR34 changes report requested and saved bytes, unsafe profiles and failed verification refuse");
}

static void coverage_cr31(void)
{
    SwitchTest s;
    unsigned i,port,ports;
    unsigned long value,data,reads,writes;
    PAL_VgaScratchCoverage before;
    for(i=0;i<12;++i) {
        coverage_setup(&s,4,1); blank_owner(&s);
        m.allow_owner_ext=1;
        m.misc=(rg_u8)(0x66u|(i&1u)); s.owner_map.regs->misc=m.misc;
        port=crtc_port();
        m.crtc[0x34]=s.et_owner.regs.crtc32_37[2]=(rg_u8)(i==9?0x10:8);
        m.crtc[0x31]=0x43;
        native_owner_write(&s,port,0x34,0);
        if(i!=9) native_owner_write(&s,port+1u,8,0);
        native_owner_write(&s,port,0x31,0);
        assert(!s.et_owner.cr31_seen && s.owner_map.valid);
        if(i!=0 && i!=11) assert(pal_vdd_page_resolve_native(0xa0,100));
        before=s.owner_map.coverage;
        reads=m.aperture_reads; writes=m.aperture_writes;
        data=m.data_writes; ports=bus_ports; value=0x12345600UL;
        if(i==5) m.misc^=2u;
        if(i==6) m.crtc_index=0x30;
        if(i==7) m.bank^=1u;
        if(i!=4) {
            assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,port+1u,&value));
            if((i>=5 && i<=7) || i==9) {
                assert(!s.et_owner.cr31_seen && !s.owner_map.valid && !s.owner_map.exposed &&
                       !pal_vdd_page_resolve_native(0xa0,100));
                continue;
            }
            assert(value==0x12345643UL && bus_ports==ports+4 && s.et_owner.cr31_seen &&
                   s.et_owner.cr31==0x43 && s.owner_map.valid && s.owner_map.exposed==(i!=0 && i!=11) &&
                   !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)));
        }
        if(i==11) {
            assert(pal_vga_owner_map_seed(&s.owner_map,&clients[0].image,s.owner_map.regs)==PAL_VGA_SEED_OK);
            assert(!s.et_owner.cr31_seen);
            continue;
        }
        if(i==2) {
            m.crtc[0x31]^=1u;
            assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,port+1u,&value));
            assert(!s.owner_map.valid && !s.owner_map.exposed && s.et_owner.cr31==0x43 &&
                   s.owner_map.loss.reason==PAL_VGA_LOSS_CONTRADICTION);
            continue;
        }
        if(i==1) {
            assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,port+1u,&value));
            assert(value==0x12345643UL && s.owner_map.valid && s.owner_map.exposed==1UL);
        }
        if(i==8) m.corrupt_control=1;
        expect_out_closed=1;
        if(i==1) native_owner_write(&s,port,0x4331,1);
        else native_owner_write(&s,port+1u,i==3?3u:i==10?0x42u:0x43u,0);
        assert(!expect_out_closed && !s.owner_map.exposed && data+1==m.data_writes &&
               reads==m.aperture_reads && writes==m.aperture_writes);
        if(i<2) {
            assert(s.owner_map.valid && s.et_owner.cr31==0x43 &&
                   !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)) &&
                   pal_vdd_page_resolve_native(0xa0,100));
        } else {
            assert(!s.owner_map.valid && !pal_vdd_page_resolve_native(0xa0,100));
            if(i==4) assert(s.owner_map.loss.reason==PAL_VGA_LOSS_EXTENSION);
            else if(i==8) assert(s.owner_map.loss.reason==PAL_VGA_LOSS_CONTRADICTION);
            else assert(pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==
                        (i==3?0xb10343UL:0xb14243UL));
        }
    }
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: ET4000 CR31 original IN, fenced identical byte and word OUT, demand remap and epoch reset");
    puts("PASS: CR31 unknown prior, stale data, wrong selector, Misc, bank, unsafe profile and changed bits refuse");
}

static void coverage_seq_controls(void)
{
    SwitchTest s;
    PAL_VgaScratchCoverage before;
    unsigned i,index,words;
    unsigned long data,reads,writes,value;
    rg_u8 prior,request;
    for(index=6;index<=7;++index) for(i=0;i<9;++i) {
        coverage_setup(&s,4,1);
        m.allow_owner_ext=1;
        m.crtc[0x34]=s.et_owner.regs.crtc32_37[2]=8;
        prior=s.et_owner.regs.seq6_7[index-6u];
        assert(m.seq[index]==prior);
        /* Leave a different index selected before word OUT. */
        native_owner_write(&s,0x3c4,i&1u?2u:index,0);
        if(i) assert(pal_vdd_page_resolve_native(0xa0,100));
        before=s.owner_map.coverage;
        data=m.data_writes; words=bus_words;
        reads=m.aperture_reads; writes=m.aperture_writes;
        request=(rg_u8)(prior^(i==3?2u:i==4?0x80u:0u));
        if(i==5) m.corrupt_control=1;
        if(i==6) m.bank^=1u;
        if(i==7) m.misc^=2u;
        if(i==8) {
            fence_badlow=1; value=prior;
            assert(!pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_OUT,0x3c5,&value));
            assert(m.data_writes==data && m.seq[index]==prior);
            continue;
        }
        expect_out_closed=1;
        if(i&1u) native_owner_write(&s,0x3c4,((unsigned long)request<<8)|index,1);
        else native_owner_write(&s,0x3c5,request,0);
        assert(!expect_out_closed && !s.owner_map.exposed && m.data_writes==data+1 &&
               words+(i&1u)==bus_words && m.seq_index==index &&
               m.seq[index]==(request^m.corrupt_control) &&
               s.et_owner.regs.seq6_7[index-6u]==prior &&
               m.aperture_reads==reads && m.aperture_writes==writes);
        if(i<3) {
            assert(s.owner_map.valid && pal_vga_owner_map_ready(&s.owner_map) &&
                   !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)) &&
                   pal_vdd_page_resolve_native(0xa0,100));
        } else {
            assert(!s.owner_map.valid && !s.owner_map.coverage.store &&
                   !pal_vdd_page_resolve_native(0xa0,100));
            if(i<5) assert(pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==
                          (((0x80UL|index)<<16)|((unsigned long)request<<8)|prior));
            else assert(pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==
                        (0xd6c500UL|index));
        }
    }
    coverage_setup(&s,1,0); m.allow_owner_ext=1;
    native_owner_write(&s,0x3c4,((unsigned long)m.seq[6]<<8)|6u,1);
    assert(!s.owner_map.valid && s.owner_map.loss.reason==PAL_VGA_LOSS_EXTENSION);
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: ET4000 SR06/07 checked repeat, byte and indexed word, fenced before OUT and remapped on demand");
    puts("PASS: changed SR06/07 bytes retained, readback and fence faults refuse, generic VGA stays unqualified");
}

static void coverage_crtc_controls(void)
{
    SwitchTest s;
    PAL_VgaContextImage image;
    ET4K_ExtRegisters extra;
    PAL_VgaScratchCoverage before;
    unsigned i,index,port;
    unsigned long data,reads,writes,value;
    rg_u8 prior,request;
    for(i=0;i<4;++i) {
        coverage_setup(&s,4,1); blank_owner(&s);
        m.allow_owner_ext=1;
        m.misc=(rg_u8)(0x66u|(i&1u)); s.owner_map.regs->misc=m.misc;
        m.crtc[0x34]=s.et_owner.regs.crtc32_37[2]=8;
        port=crtc_port();
        for(index=0x32;index<=0x37;++index) {
            prior=s.et_owner.regs.crtc32_37[index-0x32u];
            assert(m.crtc[index]==prior);
            if(i>=2) assert(pal_vdd_page_resolve_native(0xa0,100));
            before=s.owner_map.coverage;
            reads=m.aperture_reads; writes=m.aperture_writes; data=m.data_writes;
            native_owner_write(&s,port,index,0);
            value=0;
            assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,port+1u,&value));
            assert(value==prior && s.owner_map.valid);
            if(i==1 || i==2) native_owner_write(&s,port,0x0e,0);
            expect_out_closed=1;
            if(i==1 || i==2) native_owner_write(&s,port,((unsigned long)prior<<8)|index,1);
            else native_owner_write(&s,port+1u,prior,0);
            assert(!expect_out_closed && !s.owner_map.exposed && s.owner_map.valid &&
                   pal_vga_owner_map_ready(&s.owner_map) && m.crtc_index==index &&
                   m.crtc[index]==prior && s.et_owner.regs.crtc32_37[index-0x32u]==prior &&
                   data+1==m.data_writes && reads==m.aperture_reads && writes==m.aperture_writes &&
                   !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)));
        }
        assert(pal_vdd_page_resolve_native(0xa0,100));
    }
    /* Cross the actual owner adapter, then replay the immutable entry
     * extensions with standard protection set. Exercise each decode. */
    for(i=0;i<2u;++i) {
        coverage_setup(&s,4,1); blank_owner(&s);
        m.allow_owner_ext=1;
        m.misc=(rg_u8)(0x66u|i); s.owner_map.regs->misc=m.misc;
        m.crtc[0x34]=s.et_owner.regs.crtc32_37[2]=8;
        m.crtc[0x11]&=0x7fu; s.owner_map.regs->crtc[0x11]=m.crtc[0x11];
        extra=s.et_owner.regs;
        for(index=0x33;index<=0x35;index+=2) {
            assert(pal_vdd_page_resolve_native(0xa0,100));
            prior=m.crtc[index];
            request=(rg_u8)(prior^et4k_scanout_mask(index));
            expect_out_closed=1;
            native_owner_write(&s,crtc_port(),((unsigned long)request<<8)|index,1);
            assert(!expect_out_closed && !s.owner_map.exposed && s.owner_map.valid &&
                   m.crtc[index]==request && s.et_owner.regs.crtc32_37[index-0x32u]==request);
        }
        m.crtc[0x11]|=0x80u; /* standard CR11 can change after seed */
        prior=m.crtc[0x35]; request=(rg_u8)(prior^0x0fu);
        native_owner_write(&s,crtc_port()+1u,request,0);
        assert(s.owner_map.valid && m.crtc[0x35]==prior && pal_vdd_page_resolve_native(0xa0,100));
        m.drop_unlock=1;
        assert(!et4k_restore_context_extensions(&io,&extra,1) && m.crtc_index==0x35u &&
               (m.crtc[0x11]&0x80u) && m.crtc[0x35]==prior);
        m.drop_unlock=0;
        assert(et4k_restore_context_extensions(&io,&extra,1) && m.crtc_index==0x35u &&
               (m.crtc[0x11]&0x80u) && !memcmp(extra.crtc32_37,m.crtc+0x32,6u));
    }
    puts("PASS: ET4000AX scanout changes fence and remap, protected CR35 readback, blanked replay restores selector and protection");
    for(index=0x32;index<=0x37;++index) {
        coverage_setup(&s,4,1); blank_owner(&s);
        m.allow_owner_ext=1;
        m.crtc[0x34]=s.et_owner.regs.crtc32_37[2]=8;
        m.crtc[0x11]|=0x80u;
        prior=m.crtc[index];
        request=(rg_u8)(prior^(index==0x35u?0x40u:index==0x33u?0x10u:1u));
        assert(pal_vdd_page_resolve_native(0xa0,100));
        expect_out_closed=1;
        native_owner_write(&s,crtc_port(),((unsigned long)request<<8)|index,1);
        /* Protection may suppress the changed bit. The request itself
         * must still fail, even if the hardware kept its old byte. */
        if(index==0x35u) assert(m.crtc[index]==prior);
        assert(!expect_out_closed && !s.owner_map.valid && !s.owner_map.exposed &&
               !pal_vdd_page_resolve_native(0xa0,100) &&
               pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==
               (((0x80UL|index)<<16)|((unsigned long)request<<8)|prior));
    }
    coverage_setup(&s,4,1); blank_owner(&s);
    m.allow_owner_ext=1; m.corrupt_control=1;
    m.crtc[0x34]=s.et_owner.regs.crtc32_37[2]=8;
    native_owner_write(&s,crtc_port(),((unsigned long)m.crtc[0x35]<<8)|0x35u,1);
    assert(!s.owner_map.valid && s.owner_map.loss.reason==PAL_VGA_LOSS_CONTRADICTION &&
           !pal_vdd_page_resolve_native(0xa0,100));
    coverage_setup(&s,4,1);
    image=clients[0].image; extra=clients[0].extra;
    extra.crtc32_37[3]|=0x40u; image.extra=&extra;
    assert(pal_vga_owner_map_seed(&s.owner_map,&image,s.owner_map.regs)==PAL_VGA_SEED_BOARD &&
           !s.owner_map.valid && !s.et_owner.regs.valid && !pal_vdd_page_resolve_native(0xa0,100));
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: CR32-37 exact repeats on both CRTC pairs, scalar and indexed, closure and demand remap");
    puts("PASS: CR32-37 changed requests retain exact evidence even for protected CR35");
    puts("PASS: corrupt CR35 readback and alternate read-modify-write owner seed refuse");
}

/* Exercise real owner callbacks with the stock Windows byte order, including
 * its CR34 and CR31 reads. Injections cover both qualification boundaries. */
static void coverage_profile_reset(void)
{
    SwitchTest s;
    unsigned trial,i;
    unsigned long value=0,reads,writes;
    PAL_VgaScratchCoverage before;
    for(trial=0;trial<19u;++trial) {
        int text=trial>=11u;
        coverage_setup(&s,4,1);
        m.measured_reset=m.owner_key_test=m.allow_owner_ext=1;
        m.misc=s.owner_map.regs->misc=(rg_u8)(trial==1u || text?0xe3u:0x67u);
        m.bank=s.et_owner.regs.bank=(rg_u8)(trial==1u?0x11u:0);
        m.seq[0]=s.owner_map.regs->seq[0]=3;
        m.seq[1]=s.owner_map.regs->seq[1]=(rg_u8)(text?1:0);
        if(text) {
            s.et_owner.system_only=(rg_u8)(trial!=12u);
            m.seq[4]=s.owner_map.regs->seq[4]=6;
        }
        m.seq[6]=s.et_owner.regs.seq6_7[0]=0;
        m.seq[7]=s.et_owner.regs.seq6_7[1]=0xfc;
        m.crtc[0x34]=s.et_owner.regs.crtc32_37[2]=8;
        m.crtc[0x31]=m.crtc[0x3f]=0;
        m.attr[0x16]=s.et_owner.regs.attr16=0;
        m.ac_data=s.context.access.attr_data=1;
        m.attr_index=s.context.access.attr_index=0;
        s.context.access.color_io=1;
        native_owner_write(&s,0x3bf,3,0);
        native_owner_write(&s,0x3d8,0xa0,0);
        assert(s.et_owner.key_seen);
        assert(pal_vdd_page_resolve_native(0xa0,100));
        reads=m.aperture_reads; writes=m.aperture_writes;
        before=s.owner_map.coverage;
        if(trial==2) m.crtc[0x3f]=1;
        if(trial==3) m.drop_ext_select=1;
        if(trial==4) s.context.access.attr_index=32;
        native_owner_write(&s,0x3c4,0,0);
        expect_out_closed=1;
        native_owner_write(&s,0x3c5,1,0);
        assert(!s.owner_map.exposed && !expect_out_closed &&
               pal_vga_owner_map_preview(&s.owner_map,0xa0000UL,&s.context.scratch)==PAL_VGA_ADMIT_BLOCKED);
        if((trial>=2 && trial<=4) || trial==12) {
            assert(s.owner_map.config==PAL_VGA_CONFIG_BLOCKED && !s.et_owner.setup_verified &&
                   s.owner_map.blocked_write.value==1 && m.crtc_index==s.owner_map.regs->crtc_index);
            continue;
        }
        assert(s.owner_map.config==PAL_VGA_CONFIG_PROFILE_RESET);
        if(trial==5) {
            native_owner_write(&s,0x3c4,0x0300,1);
            assert(!s.owner_map.valid && s.owner_map.loss.reason==PAL_VGA_LOSS_SEQUENCE);
            continue;
        }
        if(trial==6) m.force_clock=1;
        native_owner_write(&s,0x3c4,text && trial!=13?0x0001:0x0101,1);
        if(trial==6 || trial==13) {
            assert(!s.owner_map.valid && !s.et_owner.setup_verified);
            continue;
        }
        native_owner_write(&s,0x3c4,text?0x0302:0x0f02,1);
        native_owner_write(&s,0x3c4,0x0003,1);
        native_owner_write(&s,0x3c4,text?0x0204:0x0604,1);
        native_owner_write(&s,0x3c2,text?0x67:0xe3,0);
        assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3cc,&value));
        for(i=0;i<2u;++i) {
            native_owner_write(&s,0x3d4,i?0x31:0x34,0);
            assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3d5,&value));
            native_owner_write(&s,0x3d4,i?0x0031:0x0834,1);
        }
        native_owner_write(&s,0x3c4,0x0006,1);
        native_owner_write(&s,0x3c4,0xfc07,1);
        if(trial==7) m.crtc[0x3f]=1;
        if(trial==8 || trial==15) m.reset_map_change=1;
        native_owner_write(&s,0x3c4,0x0300,1);
        assert(!s.owner_map.exposed && m.seq_index==0 && m.crtc_index==0x31 &&
               m.gc_index==s.owner_map.regs->gc_index);
        if(trial==7 || trial==8 || trial==15) {
            assert(!s.owner_map.valid && s.owner_map.loss.reason==PAL_VGA_LOSS_REFRESH &&
                   !s.et_owner.setup_verified && !pal_vdd_page_resolve_native(0xa0,100));
            continue;
        }
        if(text) {
            assert(pal_vga_owner_map_ready(&s.owner_map) && s.owner_map.valid &&
                   !s.et_owner.setup_verified && s.et_owner.text_verified &&
                   !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)));
            if(trial==14) m.crtc[0x3f]=1;
            native_owner_write(&s,0x3d4,0x003f,1);
            assert(!s.owner_map.exposed && m.aperture_reads==reads && m.aperture_writes==writes);
            if(trial==14) assert(!s.owner_map.valid && s.owner_map.loss.reason==PAL_VGA_LOSS_CONTRADICTION);
            else {
                static const rg_u8 text_gc[]={0,0,0,0,0,0x10,0x0e,0,255};
                assert(s.owner_map.valid && pal_vga_owner_map_ready(&s.owner_map));
                m.ac_repeat_io=1; m.attr[0x17]=0;
                for(i=0;i<9;++i) native_owner_write(&s,0x3ce,(text_gc[i]<<8)|i,1);
                for(i=0x16;i<=0x17;++i) {
                    assert(pal_vdd_page_resolve_native(0xb8,100));
                    assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3da,&value));
                    native_owner_write(&s,0x3c0,i,0);
                    expect_out_closed=1;
                    native_owner_write(&s,0x3c0,0,0);
                    assert(!expect_out_closed && s.owner_map.valid && !s.owner_map.exposed);
                }
                native_owner_write(&s,0x3bf,1,0);
                assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3cc,&value));
                native_owner_write(&s,0x3d8,0x29,0);
                assert(s.owner_map.valid && s.et_owner.disable_seen && !s.et_owner.text_verified &&
                       pal_vdd_page_resolve_native(0xb8,100));
                expect_out_closed=1;
                native_owner_write(&s,0x3c4,0x0402,1);
                assert(!expect_out_closed && !s.owner_map.exposed);
                native_owner_write(&s,0x3c4,0x0704,1);
                native_owner_write(&s,0x3ce,0x0005,1);
                assert(pal_vga_owner_map_preview(&s.owner_map,0xa0000UL,&s.context.scratch)!=PAL_VGA_ADMIT_DIRECT);
                native_owner_write(&s,0x3ce,0x0406,1);
                native_owner_write(&s,0x3c4,0x2001,1);
                assert(pal_vga_owner_map_preview(&s.owner_map,0xa0000UL,&s.context.scratch)!=PAL_VGA_ADMIT_DIRECT);
                native_owner_write(&s,0x3c4,0x0001,1);
                assert(!s.owner_map.exposed && pal_vdd_page_resolve_native(0xa0,100));
                expect_out_closed=1;
                native_owner_write(&s,0x3c4,0x0302,1);
                assert(!expect_out_closed && !s.owner_map.exposed);
                native_owner_write(&s,0x3c4,0x0204,1);
                native_owner_write(&s,0x3ce,0x1005,1);
                native_owner_write(&s,0x3ce,0x0e06,1);
                /* v0308 first B800 fault: blanked, no prior mapping. */
                native_owner_write(&s,0x3c4,0x2001,1);
                assert(!s.owner_map.exposed && s.owner_map.regs->seq[1]==0x20);
                assert(pal_vdd_page_resolve_native(0xb8,100) &&
                       route_pte[0][24]==0xb8007UL && s.owner_map.exposed==(1UL<<24) &&
                       !pal_vga_coverage_clean(&s.owner_map.coverage,0));
                native_owner_write(&s,0x3c4,0x0001,1);
                assert(s.owner_map.valid && s.owner_map.exposed==(1UL<<24));
                native_owner_write(&s,0x3c4,0x2001,1);
                if(trial>=16) {
                    unsigned long code,ports;
                    /* Each variant has the original E9/07 masked signature
                     * except the last, which exercises the generic row refusal. */
                    if(trial==18) native_owner_write(&s,0x3ce,0x0101,1);
                    else {
                        native_owner_write(&s,0x3c4,0x0304,1);
                        if(trial==17) native_owner_write(&s,0x3c4,0x0102,1);
                    }
                    assert(!s.owner_map.exposed && !pal_vdd_page_resolve_native(0xb8,100));
                    assert(s.owner_map.valid && s.owner_map.row_failure==0xb801u &&
                           pal_vdd_page_route.admission==PAL_VGA_ADMIT_UNPROVEN);
                    ports=m.io_count;
                    code=pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xb8);
                    assert(code==(trial==16?0x080301UL:trial==17?0x080303UL:0x04b801UL));
                    assert(ports==m.io_count && !s.owner_map.exposed);
                }
                assert(reads==m.aperture_reads && writes==m.aperture_writes);
            }
            continue;
        }
        assert(s.owner_map.valid && pal_vga_owner_map_ready(&s.owner_map) && s.et_owner.setup_verified &&
               !memcmp(before.dirty,s.owner_map.coverage.dirty,sizeof(before.dirty)) &&
               pal_vdd_page_resolve_native(0xa0,100));
        if(trial==10) m.crtc[0x3f]=1; /* Changed after release; OUT would hide it. */
        expect_out_closed=1;
        native_owner_write(&s,0x3d4,trial==9?0x013f:0x003f,1);
        assert(!expect_out_closed && !s.owner_map.exposed && m.aperture_reads==reads &&
               m.aperture_writes==writes);
        if(trial==10) assert(!s.owner_map.valid && s.owner_map.loss.reason==PAL_VGA_LOSS_CONTRADICTION &&
                             m.crtc[0x3f]==0 && !pal_vdd_page_resolve_native(0xa0,100));
        else if(trial==9) assert(!s.owner_map.valid && s.owner_map.loss.reason==PAL_VGA_LOSS_INDEXED_WRITE);
        else {
            assert(s.owner_map.valid && pal_vdd_page_resolve_native(0xa0,100));
            value=0;
            assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3d5,&value));
            assert(value==0 && s.owner_map.valid);
            expect_out_closed=1;
            native_owner_write(&s,0x3d5,0,0);
            assert(!expect_out_closed && s.owner_map.valid && !s.owner_map.exposed);
        }
    }
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: exact B800 text mismatch, multiple masked-register differences and common row refusal");
    puts("PASS: text attributes, KEY close and qualified plane-2 A000 demand with B800 handback");
    puts("PASS: system-only text return, sequence selection, release checks and late CR3F prior mismatch");
    puts("PASS: measured reset profile, ordered data, live inventory, selector recovery, CR3F zero and demand remap");
}
static void coverage_attr_repeats(void)
{
    SwitchTest s;
    unsigned trial,i,index,status,samples;
    unsigned long value=0,reads,writes,data;
    for(trial=0;trial<9u;++trial) {
        coverage_setup(&s,4,1);
        /* Release and its setting of setup_verified are exercised above. */
        s.et_owner.setup_verified=(rg_u8)(trial!=7);
        s.et_owner.regs.attr16=m.attr[0x16]=m.attr[0x17]=0;
        m.seq[0]=s.owner_map.regs->seq[0]=3;
        m.seq[1]=s.owner_map.regs->seq[1]=1; m.seq[2]=s.owner_map.regs->seq[2]=15;
        m.seq[3]=s.owner_map.regs->seq[3]=0;
        m.ac_repeat_io=1;
        m.misc=s.owner_map.regs->misc=0xe3; s.context.access.color_io=1;
        for(i=0;i<2u;++i) {
            index=0x16u+i;
            assert(pal_vdd_page_resolve_native(0xa0,100));
            assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3da,&value));
            if(trial==4) index|=32u;
            native_owner_write(&s,0x3c0,index,0);
            assert(m.ac_data && s.context.access.attr_data && s.owner_map.exposed);
            status=m.status_reads; samples=m.ac_reads; data=m.data_writes;
            reads=m.aperture_reads; writes=m.aperture_writes;
            if(trial==1 && i==1) m.attr[index]=1;
            if(trial==2) m.corrupt_ac=1;
            if(trial==3) m.attr_index=0x17;
            if(trial==5) s.context.access.known&=~PAL_VGA_KNOWN_AC;
            if(trial==8) s.context.access.known&=~PAL_VGA_KNOWN_MISC;
            expect_out_closed=1;
            native_owner_write(&s,0x3c0,trial==6?0x80u:0u,0);
            assert(!expect_out_closed && !s.owner_map.exposed && m.data_writes==data+1 &&
                   m.aperture_reads==reads && m.aperture_writes==writes && m.status_reads==status);
            if(!trial || (trial==1 && !i)) {
                assert(s.owner_map.valid && pal_vga_owner_map_ready(&s.owner_map) &&
                       !m.ac_data && !s.context.access.attr_data && m.ac_reads==samples+2 &&
                       m.attr_index==index && s.context.access.attr_index==index);
            } else {
                assert(!s.owner_map.valid && !pal_vdd_page_resolve_native(0xa0,100) &&
                       s.owner_map.loss.port==0x3c0 && s.owner_map.loss.index==index);
                assert(pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==
                       (((0x40UL|s.owner_map.loss.reason)<<16)|(index<<8)|(trial==6?0x80u:0u)));
                break;
            }
        }
        if(!trial) assert(pal_vdd_page_resolve_native(0xa0,100));
    }
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: AC16/17 verified live zero repeats, no status read or extra OUT, phase and exact failure evidence");
}
static void coverage_setup_key_disable(void)
{
    static const rg_u8 gc_setup[9]={0,0,0,0,0,0,5,15,255};
    SwitchTest s;
    unsigned trial;
    unsigned long value=0;
    for(trial=0;trial<7u;++trial) {
        coverage_setup(&s,4,1);
        s.et_owner.system_only=(rg_u8)(trial!=1);
        s.et_owner.setup_verified=1; s.et_owner.attr_stage=(rg_u8)(trial==2?1:2);
        s.et_owner.regs.seq6_7[0]=m.seq[6]=0; s.et_owner.regs.seq6_7[1]=m.seq[7]=0xfc;
        m.crtc[0x31]=m.crtc[0x3f]=0;
        m.owner_key_test=1; m.misc=s.owner_map.regs->misc=0xe3;
        m.seq[0]=s.owner_map.regs->seq[0]=3; m.seq[1]=s.owner_map.regs->seq[1]=1;
        m.seq[2]=s.owner_map.regs->seq[2]=15; m.seq[3]=s.owner_map.regs->seq[3]=0;
        memcpy(m.gc,gc_setup,9); memcpy(s.owner_map.regs->gc,gc_setup,9);
        assert(pal_vdd_page_resolve_native(0xa0,100));
        expect_out_closed=1;
        native_owner_write(&s,0x3bf,1,0);
        assert(!expect_out_closed && !s.owner_map.exposed);
        if(trial==1 || trial==2) {
            assert(!s.owner_map.valid && !s.et_owner.disable_seen);
            continue;
        }
        assert(s.owner_map.config==PAL_VGA_CONFIG_SEQUENCE &&
               pal_vga_owner_map_preview(&s.owner_map,0xa0000UL,&s.context.scratch)==PAL_VGA_ADMIT_BLOCKED);
        if(trial!=3) assert(pal_win31_vdd_context_port(&s.context,&s.map,100,PAL_WIN31_IO_BYTE_IN,0x3cc,&value));
        if(trial==4) m.gc[5]=1;
        native_owner_write(&s,0x3d8,trial==5?0xa0:0x29,0);
        if(trial>=3 && trial<=5) {
            assert(!s.owner_map.valid && !s.et_owner.disable_seen);
            continue;
        }
        assert(s.owner_map.valid && s.et_owner.disable_seen && !s.et_owner.key_seen &&
               !s.et_owner.setup_verified && pal_vdd_page_resolve_native(0xa0,100));
        if(trial==6) {
            /* Unsupported bank change cannot retain the map. */
            m.key=1; native_owner_write(&s,0x3cd,0x11,0);
            assert(!s.owner_map.valid && !s.owner_map.exposed);
        } else {
            native_owner_write(&s,0x3c4,0x2101,1);
            assert(s.owner_map.valid && s.et_owner.disable_seen);
            native_owner_write(&s,0x3bf,3,0); native_owner_write(&s,0x3d8,0xa0,0);
            assert(s.owner_map.valid && !s.et_owner.disable_seen && s.et_owner.key_seen);
        }
    }
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: system-only ordered KEY disable, closed interval, verified pipeline, limited planar mapping and explicit re-enable");
}
static void coverage_extended_config(void)
{
    SwitchTest s;
    unsigned closes,keys;
    unsigned long reads,writes,data;
    coverage_setup(&s,4,1); blank_owner(&s);
    assert(pal_vdd_page_resolve_native(0xa0,100));
    closes=fence_closes; keys=m.key_count;
    reads=m.aperture_reads; writes=m.aperture_writes;
    expect_out_closed=1;
    native_owner_write(&s,0x3c4,0x0100,1);
    assert(!expect_out_closed && fence_closes==closes+2u && !m.key &&
           s.owner_map.config==PAL_VGA_CONFIG_BLOCKED && !s.owner_map.exposed &&
           s.owner_map.coverage.store && !pal_vga_coverage_clean(&s.owner_map.coverage,17));
    data=m.data_writes;
    native_owner_write(&s,0x3c4,0x0300,1);
    assert(m.seq[0]==3 && m.data_writes==data+1 && m.key_count==keys &&
           s.owner_map.config==PAL_VGA_CONFIG_BLOCKED &&
           !pal_vdd_page_resolve_native(0xa0,100) && route_maps==1 &&
           m.aperture_reads==reads && m.aperture_writes==writes);
    assert(pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==0x500103UL);
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED && !switch_deliver(&s) &&
           m.aperture_reads==reads && m.aperture_writes==writes);
    puts("PASS: blocked ET4000 reset retains first normalized request and previous byte through release");
    /* Exercise the planner without sending unsupported clock changes
     * to the strict physical mock. Check the normal page gate. */
    coverage_setup(&s,4,1);
    data=m.seq[1];
    pal_vga_owner_map_prepare(&s.owner_map,&s.context.access,0x3c4,2,
                              (unsigned)(((data^1u)<<8)|1u));
    assert(!pal_vdd_page_resolve_native(0xa0,100) && !route_maps &&
           pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==
           (0x510000UL|((data^1u)<<8)|data));
    coverage_setup(&s,4,1);
    data=m.misc;
    pal_vga_owner_map_prepare(&s.owner_map,&s.context.access,0x3c2,1,(unsigned)(data^4u));
    assert(!pal_vdd_page_resolve_native(0xa0,100) && !route_maps &&
           pal_win31_vdd_page_layout_diagnostic(&pal_vdd_page_route,0xa0)==
           (0x520000UL|((data^4u)<<8)|data));
    puts("PASS: blocked SR01 and Misc forecasts report requested and prior bytes without hardware probes");
    /* Any unknown extension data OUT needs closure, not just an
     * ordinary standard register transition. No extension replay. */
    coverage_setup(&s,4,1); blank_owner(&s);
    assert(pal_vdd_page_resolve_native(0xa0,100));
    closes=fence_closes;
    native_owner_write(&s,0x3d4,0x36,0);
    assert(fence_closes==closes && route_pte[0][0]==0xa0007UL);
    m.allow_owner_ext=1; expect_out_closed=1;
    native_owner_write(&s,0x3d5,0x53,0);
    assert(!expect_out_closed && fence_closes==closes+2u && !s.owner_map.exposed &&
           m.crtc[0x36]==0x53 && s.owner_map.config==PAL_VGA_CONFIG_BLOCKED &&
           !s.owner_map.coverage.store && !pal_vdd_page_resolve_native(0xa0,100));
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: unqualified extension reset and configuration fence first, cannot refresh from standard state alone, no KEY or aperture probe");
}
static void direct_capture_readonly(unsigned pages,int et)
{
    unsigned p;
    unsigned long writes;
    rg_u8 expected[4];
    for(p=0;p<2u;++p) {
        context_setup(pages,et);
        assert(rg_video_switch(&owner,&clients[0].slot)==RG_VIDEO_OK);
        m.cr22=1;
        memcpy(expected,m.latch,4u);
        writes=m.aperture_writes;
        clients[0].fail_read=(int)p; /* backing verification failure */
        assert(pal_vga_context_capture_direct(binding,&clients[0].image,&live_access,
               live_scratch.address,transfer_buf,sizeof(transfer_buf))==!p);
        assert(m.aperture_writes==writes && clients[0].image.valid==!p);
        if(!p) assert(!memcmp(expected,clients[0].image.latches.bytes,4u));
        else assert(!clients[0].image.latches.valid);
    }
    puts("PASS: direct latch snapshot and full verification are aperture-read-only, backing failure invalidates image");
}

typedef struct V86Code {
    rg_offset start;
    rg_u8 bytes[16];
    unsigned size,calls;
} V86Code;

static int v86_fetch(void *cookie,rg_offset address,rg_u8 *value)
{
    V86Code *c=(V86Code *)cookie;
    ++c->calls;
    if(address<c->start || address-c->start>=c->size) return 0;
    *value=c->bytes[address-c->start]; return 1;
}
static void v86_frame(RG_V86Frame *f,V86Code *c)
{
    unsigned i;
    memset(f,0,sizeof(*f)); memset(c,0,sizeof(*c));
    f->flags=0x20202UL; f->ip=0x100;
    for(i=0;i<8u;++i) f->gpr[i]=0x879a2310UL+0x101UL*i;
    f->seg[RG_V86_CS]=0x2000; f->seg[RG_V86_DS]=0xa000;
    f->seg[RG_V86_SS]=0xb000; f->seg[RG_V86_ES]=0x1000;
    f->seg[RG_V86_FS]=0x3000; f->seg[RG_V86_GS]=0x4000;
    c->start=0x20100UL;
}
static void v86_decoder_tests(void)
{
    RG_V86Frame f,before,expected;
    V86Code c;
    RG_V86Byte b,unchanged;
    static const unsigned prefixes[]={0x26,0x2e,0x36,0x3e,0x64,0x65};
    static const unsigned bases[]={0x4f29,0x502a,0x512b,0x522c,
                                   0x2916,0x2a17,0x2815,0x2613};
    unsigned seg,mod,rm,reg,writing,n,op,shortlen;
    unsigned long off;
    /* Distinct low and high register bytes and all 16-bit addressing
     * forms, every segment override, both directions, all byte regs. */
    for(seg=0;seg<7u;++seg) for(mod=0;mod<3u;++mod)
    for(rm=0;rm<8u;++rm) for(reg=0;reg<8u;++reg)
    for(writing=0;writing<2u;++writing) {
        unsigned actual,shift;
        v86_frame(&f,&c); before=f; n=0;
        if(seg<6u) c.bytes[n++]=(rg_u8)prefixes[seg];
        c.bytes[n++]=(rg_u8)(writing?0x88u:0x8au);
        c.bytes[n++]=(rg_u8)((mod<<6)|(reg<<3)|rm);
        off=bases[rm];
        if(mod==0u && rm==6u) {
            c.bytes[n++]=0x34; c.bytes[n++]=0x12; off=0x1234;
        } else if(mod==1u) {
            c.bytes[n++]=0x81; off=(off+65536UL-127UL)&0xffffUL;
        } else if(mod==2u) {
            c.bytes[n++]=0x01; c.bytes[n++]=0xda; off=(off+0xda01UL)&0xffffUL;
        }
        actual=seg<6u?seg:((rm==2u || rm==3u || (rm==6u && mod))?RG_V86_SS:RG_V86_DS);
        c.size=n;
        assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_OK);
        assert(b.address==16UL*f.seg[actual]+off && b.length==n &&
               b.reg==reg && b.writing==writing && c.calls==n);
        assert(!memcmp(&f,&before,sizeof(f)));
        shift=(reg&4u)?8u:0u;
        if(writing) assert(b.value==(rg_u8)(f.gpr[reg&3u]>>shift));
        expected=f; expected.ip+=n;
        if(!writing) expected.gpr[reg&3u]=(expected.gpr[reg&3u]&~(0xffUL<<shift))|(0x94UL<<shift);
        rg_v86_byte_retire(&f,&b,0x94);
        assert(!memcmp(&f,&expected,sizeof(f)));
        /* Every truncation point, not just final byte. */
        memset(&unchanged,0x5a,sizeof(unchanged)); b=unchanged;
        for(shortlen=0;shortlen<n;++shortlen) {
            c.size=shortlen;
            assert(rg_v86_byte_decode(&before,v86_fetch,&c,&b)==RG_V86_DECODE_FETCH);
            assert(!memcmp(&b,&unchanged,sizeof(b)));
        }
    }
    /* Every first opcode outside the narrow grammar is rejected. */
    for(op=0;op<256u;++op) {
        if(op==0xa0u || op==0xa2u || op==0x88u || op==0x8au || op==0xc6u) continue;
        v86_frame(&f,&c); c.size=16; c.bytes[0]=(rg_u8)op;
        assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_UNSUPPORTED);
    }
    v86_frame(&f,&c);
    c.bytes[0]=0xc6; c.bytes[1]=0x46; c.bytes[2]=0xff; c.bytes[3]=0x5a; c.size=4;
    f.gpr[RG_V86_BP]=0x98760000UL; f.seg[RG_V86_SS]=0x9000;
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_OK);
    assert(b.address==0x9ffffUL && b.writing && b.value==0x5a && b.length==4);
    c.bytes[1]=0x4e;
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_UNSUPPORTED);
    c.bytes[0]=0x88; c.bytes[1]=0xc1;
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_UNSUPPORTED);
    c.bytes[0]=0xa0; c.bytes[1]=0x34; c.bytes[2]=0x12; c.size=3;
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_OK);
    assert(b.address==0xa1234UL && !b.writing && b.reg==0);
    c.bytes[0]=0xa2;
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_OK);
    assert(b.address==0xa1234UL && b.writing && b.value==0x10);
    f.seg[RG_V86_DS]=0xffff;
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_UNSUPPORTED);
    f.seg[RG_V86_DS]=0xa000; f.ip=0xfffd; c.start=0x2fffdUL;
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_UNSUPPORTED);
    f.flags|=0x100;
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_FRAME);
    f.flags=0x10202;
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_FRAME);
    f.flags=0x30202;
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_FRAME);
    /* Watcom 32-bit omits tautological bounds, LP64 hosts must
     * still refuse any widened frame field outside native limits. */
    v86_frame(&f,&c); c.bytes[0]=0xa0; c.bytes[1]=0x34;
    c.bytes[2]=0x12; c.size=3;
#if ULONG_MAX > 0xffffffffUL
    f.flags|=0xffffffffUL+1UL;
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_FRAME);
    v86_frame(&f,&c); c.bytes[0]=0xa0; c.bytes[1]=0x34;
    c.bytes[2]=0x12; c.size=3;
    f.gpr[RG_V86_DI]=0xffffffffUL+1UL;
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_FRAME);
    f.gpr[RG_V86_DI]=0;
#endif
#if UINT_MAX > 0xffffU
    f.seg[RG_V86_GS]=0x10000U;
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_FRAME);
    f.seg[RG_V86_GS]=0;
#endif
    assert(rg_v86_byte_decode(&f,v86_fetch,&c,&b)==RG_V86_DECODE_OK);
    puts("PASS: V86 byte MOV decoder, all ModRM addresses/byte registers/segment defaults and overrides, truncations, wrap and prefix refusals");
}

/* Native-shaped Win3.1 frame and VMM service fixture. The actual
 * private image operation below is not mocked. */
#define NV_FRAME 0x80666000UL
#define NV_HIGH 0x83c00000UL
#define NV_PFN 0x004b2000UL
static const unsigned nv_gpr[8]={0x1c,0x18,0x14,0x10,0x30,0x08,0x04,0};
static const unsigned nv_seg[6]={0x38,0x28,0x34,0x3c,0x40,0x44};
static rg_u8 nv_frame[0x48];
static V86Code nv_code;
static RG_VideoVmRef nv_ref;
static unsigned long nv_vm;
static unsigned nv_scope_ok,nv_bad_alias,nv_open,nv_stores,nv_reads,nv_bad_store;
static unsigned nv_use_route,nv_mutation;
static unsigned long nv_frame_pfn,nv_code_pfn;
static void (*nv_store_hook)(void);
static void nv_store(unsigned offset,unsigned long v)
{
    unsigned i;
    for(i=0;i<4u;++i) nv_frame[offset+i]=(rg_u8)(v>>(8u*i));
}
static unsigned long nv_get(unsigned offset)
{
    unsigned i;
    unsigned long v=0;
    for(i=0;i<4u;++i) v|=(unsigned long)nv_frame[offset+i]<<(8u*i);
    return v;
}
static void nv_init(RG_VideoVmRef ref,RG_V86Frame *f)
{
    unsigned i;
    v86_frame(f,&nv_code);
    memset(nv_frame,0xa5,sizeof(nv_frame));
    for(i=0;i<8u;++i) nv_store(nv_gpr[i],f->gpr[i]);
    for(i=0;i<6u;++i) nv_store(nv_seg[i],0xa5a50000UL|f->seg[i]);
    nv_store(0x24,f->ip); nv_store(0x2c,f->flags);
    nv_ref=ref; nv_vm=ref.handle; nv_scope_ok=1;
    nv_bad_alias=nv_open=nv_stores=nv_reads=nv_bad_store=nv_use_route=nv_mutation=0;
    nv_frame_pfn=0x004a9000UL; nv_code_pfn=NV_PFN;
    nv_mem_hook=nv_close_hook=nv_store_hook=0;
    nv_code.bytes[0]=0xc6; nv_code.bytes[1]=0x06;
    nv_code.bytes[2]=0x37; nv_code.bytes[3]=0x12;
    nv_code.bytes[4]=0x57; nv_code.size=5;
}
static unsigned long nv_current(void) { return nv_vm; }
static unsigned long nv_locate(unsigned long vm,unsigned long *high)
{
    assert(vm==nv_vm); *high=NV_HIGH; return NV_FRAME;
}
static int nv_pte(unsigned long a,unsigned long *v)
{
    if(a>=NV_FRAME && a<NV_FRAME+0x1000UL) *v=nv_frame_pfn|0x67UL;
    else if(a>=0x20000UL && a<0x21000UL) *v=nv_code_pfn|7UL;
    else if(a>=NV_HIGH+0x20000UL && a<NV_HIGH+0x21000UL)
        *v=(nv_code_pfn+(nv_bad_alias?4096UL:0UL))|7UL;
    else if(nv_use_route && ((a>=0xa0000UL && a<0xc0000UL) ||
                            (a>=NV_HIGH+0xa0000UL && a<NV_HIGH+0xc0000UL))) {
        if(a>=NV_HIGH) a-=NV_HIGH;
        *v=nv_open?7UL:route_pte[nv_ref.handle-100UL][(a-0xa0000UL)/4096UL];
    } else if(a==0xa1000UL || a==NV_HIGH+0xa1000UL ||
            a==0xa0000UL || a==NV_HIGH+0xa0000UL) *v=nv_open?7UL:0;
    else return 0;
    return 1;
}
static rg_u8 nv_read(unsigned long a)
{
    ++nv_reads;
    if(a>=NV_FRAME && a<NV_FRAME+sizeof(nv_frame)) return nv_frame[a-NV_FRAME];
    if(a>=NV_HIGH+nv_code.start && a<NV_HIGH+nv_code.start+nv_code.size)
        return nv_code.bytes[a-NV_HIGH-nv_code.start];
    assert(0); return 0;
}
static void nv_write(unsigned long a,unsigned long v)
{
    assert(a==NV_FRAME+0x1cUL || a==NV_FRAME+0x24UL || a==NV_FRAME+0x2cUL);
    ++nv_stores;
    if(!nv_bad_store) nv_store((unsigned)(a-NV_FRAME),v);
    run_hook(&nv_store_hook);
}
static int nv_scope(void *cookie,RG_VideoVmRef ref)
{
    assert(!cookie);
    return nv_scope_ok && nv_ref.handle==ref.handle && nv_ref.generation==ref.generation;
}
static const PAL_Win31V86Io nv_io={nv_current,nv_locate,nv_pte,nv_read,nv_write};
static PAL_Win31PageResult nv_run(RG_VideoMap *map,IoLookup *lookup,
                                 RG_VideoVmRef ref,unsigned long page,unsigned rf)
{
    return pal_win31_page_native_instruction(map,io_lookup,lookup,ref,page,
                                             &nv_io,nv_scope,NULL,rf);
}
static void native_private_test(RG_VideoMap *map,IoLookup *lookup,
                               RG_VideoVmRef ref,rg_offset index)
{
    RG_V86Frame f;
    RG_VideoVmRef stale=ref;
    unsigned calls=lookup->calls,i;
    rg_u8 initial=clients[1].bytes[index],saved[sizeof(nv_frame)];
    PAL_VgaLatchImage latch=clients[1].image.latches;
    for(i=0;i<7u;++i) {
        nv_init(ref,&f); memcpy(saved,nv_frame,sizeof(saved));
        stale=ref;
        switch(i) {
        case 0: stale.generation+=1; break;
        case 1: nv_scope_ok=0; break;
        case 2: nv_vm=ref.handle+1; break;
        case 3: nv_open=1; break;
        case 4: nv_bad_alias=1; break;
        case 5: nv_store(0x2c,f.flags|0x10000UL); memcpy(saved,nv_frame,sizeof(saved)); break;
        default: break;
        }
        assert(nv_run(map,lookup,stale,i==6u?0xa0UL:0xa1UL,0)!=PAL_WIN31_PAGE_NATIVE_RETIRED);
        assert(lookup->calls==calls && !nv_stores && clients[1].bytes[index]==initial &&
               !memcmp(saved,nv_frame,sizeof(saved)) &&
               !memcmp(&latch,&clients[1].image.latches,sizeof(latch)));
    }
    /* Real binding refusal is terminal to the native transaction:
     * no model operation and no native retirement. */
    nv_init(ref,&f); lookup->absent=1;
    assert(nv_run(map,lookup,ref,0xa1,0)==PAL_WIN31_PAGE_TERMINAL);
    assert(lookup->calls==calls+1 && !nv_stores && clients[1].bytes[index]==initial);
    lookup->absent=0; ++calls;
    /* Actual model write, exact IP only, latches unchanged. */
    nv_init(ref,&f); memcpy(saved,nv_frame,sizeof(saved)); saved[0x24]=5;
    assert(nv_run(map,lookup,ref,0xa1,0)==PAL_WIN31_PAGE_NATIVE_RETIRED);
    assert(nv_stores==1 && lookup->calls==calls+1 && !memcmp(saved,nv_frame,sizeof(saved)));
    assert(clients[1].bytes[index]==0x57 && !memcmp(&latch,&clients[1].image.latches,sizeof(latch)));
    /* Actual model read returns AH and advances IP; RF is allowed only
     * when the caller explicitly establishes single MOV restart proof. */
    nv_init(ref,&f); nv_store(0x2c,f.flags|0x10000UL);
    nv_code.bytes[0]=0x8a; nv_code.bytes[1]=0x26; nv_code.size=4;
    memcpy(saved,nv_frame,sizeof(saved)); saved[0x24]=4; saved[0x1d]=0x57; saved[0x2e]=2;
    assert(nv_run(map,lookup,ref,0xa1,1)==PAL_WIN31_PAGE_NATIVE_RETIRED);
    assert(nv_stores==3 && lookup->calls==calls+2 && !memcmp(saved,nv_frame,sizeof(saved)));
    assert(nv_get(0x1c)==((f.gpr[RG_V86_AX]&0xffff00ffUL)|0x5700UL));
    /* Write accepted by model, failed IP publication is terminal; no
     * second byte operation or physical mapping. */
    nv_init(ref,&f); nv_bad_store=1; nv_code.bytes[4]=initial;
    assert(nv_run(map,lookup,ref,0xa1,0)==PAL_WIN31_PAGE_TERMINAL);
    assert(lookup->calls==calls+3 && nv_stores==1 && nv_get(0x24)==f.ip &&
           clients[1].bytes[index]==initial);
    puts("PASS: reusable Win3.1 native client transaction on actual private video model, exact lifetime/code/closure, registers, RF and terminal publication");
}
static void nv_owner_setup(SwitchTest *s,unsigned pages,int et)
{
    unsigned p;
    coverage_setup(s,pages,et);
    native_owner_write(s,0x3c4,0x0f02,1);
    native_owner_write(s,0x3ce,0x0001,1);
    native_owner_write(s,0x3ce,0x0003,1);
    native_owner_write(s,0x3ce,0xff08,1);
    for(p=0;p<(et?16u:15u);++p) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
    if(et) {
        for(p=1;p<pages-1u;++p) native_owner_write(s,0x3cd,p*17u,0);
        expect_out_closed=1;
        native_owner_write(s,0x3cd,pages-1u,0); /* separate read bank */
        for(p=0;p<15u;++p) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
    }
    assert(pal_vga_owner_map_preview(&s->owner_map,0xaf000UL,&s->context.scratch)==PAL_VGA_ADMIT_MEDIATE);
    m.live_model=1;
}
static void nv_owner_init(SwitchTest *s,RG_V86Frame *f,unsigned reading)
{
    nv_init(s->vm[0].ref,f);
    nv_use_route=1;
    nv_code.bytes[2]=nv_code.bytes[3]=0xff;
    if(reading) { nv_code.bytes[0]=0x8a; nv_code.bytes[1]=0x26; nv_code.size=4; }
}
static PAL_Win31PageResult nv_owner_run(SwitchTest *s,RG_VideoVmRef ref,unsigned long page,unsigned rf)
{
    return pal_win31_page_native_owner_instruction(&s->map,&s->context,ref,page,
                                      &nv_io,nv_scope,0,rf);
}
/* Exercise the actual page-hook C entry, rather than calling the
 * staged native-completion functions directly. Simulated VMM still
 * supplies independently controlled callback proof and frame I/O. */
static void nv_router_paths(unsigned pages,int et)
{
    SwitchTest s;
    RG_V86Frame f;
    IoLookup lookup;
    PAL_VgaGuestVm vm={0};
    RG_VideoVmRef ref;
    unsigned long writes,reads,maps;
    rg_offset index;
    rg_u8 initial;
    unsigned i;
    /* Real coverage grants first; bind retirement after exhaustion
     * without changing any live map or dirty history. */
    nv_owner_setup(&s,pages,et);
    memset(&lookup,0,sizeof(lookup)); memset(&pal_vdd_page_route,0,sizeof(pal_vdd_page_route));
    assert(bind_guest(&vm,1,et));
    lookup.selected.ref=s.vm[1].ref; lookup.selected.guest=&vm;
    assert(pal_win31_vdd_page_route_bind(&pal_vdd_page_route,&s.map,&s.context,
                   io_lookup,&lookup,&nv_io,nv_scope,0));
    assert(!pal_win31_vdd_page_route_bind(&pal_vdd_page_route,&s.map,&s.context,
                   io_lookup,&lookup,&nv_io,nv_scope,0));
    ref=s.vm[0].ref; nv_owner_init(&s,&f,0);
    writes=m.aperture_writes; maps=route_maps; reads=m.aperture_reads;
    assert(pal_vdd_page_resolve_native(0xaf,100) && nv_stores==1 &&
           nv_get(0x24)==f.ip+5UL && m.aperture_writes==writes+1 &&
           m.aperture_reads==reads && route_maps==maps && !lookup.calls &&
           pal_vdd_page_route.admission==PAL_VGA_ADMIT_MEDIATE &&
           pal_vdd_page_route.completion==PAL_WIN31_PAGE_NATIVE_RETIRED);
    /* Configure exact private sequential route for non-owner. */
    vm_reg_write(&vm,0x3c4,4,6); vm_reg_write(&vm,0x3c4,2,8);
    vm_reg_write(&vm,0x3ce,1,0); vm_reg_write(&vm,0x3ce,3,0);
    vm_reg_write(&vm,0x3ce,4,3); vm_reg_write(&vm,0x3ce,5,0);
    vm_reg_write(&vm,0x3ce,6,5); vm_reg_write(&vm,0x3ce,8,255);
    if(et) assert(pal_vga_guest_vm_out(&vm,0x3cd,1,0)==PAL_VGA_GUEST_OK);
    index=3UL*pages*BANK_SIZE+0x1237UL;
    initial=clients[1].bytes[index];
    ref=s.vm[1].ref; vap_current=101; nv_init(ref,&f); nv_use_route=1;
    assert(pal_vdd_page_resolve_native(0xa1,101) && nv_stores==1 &&
           nv_get(0x24)==f.ip+5UL && clients[1].bytes[index]==0x57 &&
           m.aperture_writes==writes+1 && m.aperture_reads==reads &&
           route_maps==maps && lookup.calls==1 &&
           pal_vdd_page_route.completion==PAL_WIN31_PAGE_NATIVE_RETIRED);
    nv_init(ref,&f); nv_use_route=1; nv_code.bytes[0]=0x8a;
    nv_code.bytes[1]=0x26; nv_code.size=4;
    assert(pal_vdd_page_resolve_native(0xa1,101) && nv_stores==2 &&
           nv_get(0x24)==f.ip+4UL && ((nv_get(0x1c)>>8)&255u)==0x57 &&
           m.aperture_reads==reads && m.aperture_writes==writes+1);
    /* Late native publication fault quarantines both the map and bus,
     * and a repeated hook cannot re-execute the guest byte. */
    nv_init(ref,&f); nv_use_route=1; nv_code.bytes[4]=initial; nv_bad_store=1;
    assert(!pal_vdd_page_resolve_native(0xa1,101) && nv_stores==1 &&
           pal_vdd_page_route.completion==PAL_WIN31_PAGE_TERMINAL &&
           clients[1].bytes[index]==initial && s.map.phase==RG_MAP_FAULT &&
           s.bus.phase==PAL_VDD_BUS_FAULT);
    assert(!pal_vdd_page_resolve_native(0xa1,101) && nv_stores==1 &&
           route_maps==maps && m.aperture_writes==writes+1);
    pal_vga_guest_vm_unbind(&vm);
    /* No actual V86 retirement authority, no native event or frame
     * publication, even with valid current VM and map. */
    for(i=0;i<2u;++i) {
        nv_owner_setup(&s,pages,et); memset(&pal_vdd_page_route,0,sizeof(pal_vdd_page_route));
        assert(pal_win31_vdd_page_route_bind(&pal_vdd_page_route,&s.map,&s.context,
                          io_lookup,&lookup,&nv_io,nv_scope,0));
        nv_owner_init(&s,&f,0); writes=m.aperture_writes; maps=route_maps;
        if(i==0) nv_scope_ok=0; else nv_store(0x2c,f.flags|0x10000UL);
        assert(!pal_vdd_page_resolve_native(0xaf,100) && !nv_stores &&
               m.aperture_writes==writes && route_maps==maps &&
               pal_vdd_page_route.failed && !pal_vdd_page_route.busy);
    }
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: actual page-hook router direct/mediated/private native byte dispatch, scope and RF refusal, consumed fault quarantine");
}
static void nv_mutate(void)
{
    switch(nv_mutation) {
    case 0: nv_code.bytes[2]^=1; break;
    case 1: nv_store(nv_gpr[RG_V86_BX],0x12345678UL); break;
    case 2: nv_frame_pfn+=4096UL; break;
    case 3: nv_code_pfn+=4096UL; break;
    case 4: nv_scope_ok=0; break;
    default: nv_open=1; break;
    }
}
/* The native path must retire the exact original mapping guest
 * byte, not a synthetic four-plane write or packed backing read. */
static void native_routed_owner(int et,int text)
{
    SwitchTest s;
    RG_V86Frame f;
    RG_VideoVmRef ref;
    unsigned bank,p,skip=text?7u:15u,off=text?32767u:65535u;
    unsigned long page=text?0xbfUL:0xafUL,reads,writes,ports,maps;
    rg_offset row=text?32766UL:et?262143UL:65532UL;
    rg_offset size=et?262144UL:65536UL,readrow;
    rg_u8 want[4],latches[4],original[4],value;
    if(et && !text) {
        packed_coverage_setup(&s);
        /* Exercise all sixteen independent packed selector nibbles
         * via the real fenced transport, including bank zero. */
        m.live_model=1;
        for(bank=0;bank<=16u;++bank) {
            unsigned wb=bank&15u,rb=bank==16u?0u:(bank+5u)&15u;
            unsigned edge,lane,q;
            native_owner_write(&s,0x3cd,(rb<<4)|wb,0);
            for(edge=0;edge<2u;++edge) for(lane=0;lane<4u;++lane) {
                unsigned cpu=(edge?65532u:0u)+lane;
                rg_offset wr=wb*16384UL+(edge?16383UL:0UL);
                rg_offset rr=rb*16384UL+(edge?16383UL:0UL);
                unsigned long addr=0xa0000UL+cpu;
                for(q=0;q<4u;++q) original[q]=m.plane[q][wr];
                memcpy(latches,m.latch,4);
                reads=m.aperture_reads; writes=m.aperture_writes; ports=m.io_count;
                value=(rg_u8)(bank+0x70u+lane);
                assert(pal_win31_vdd_context_byte(&s.context,&s.map,s.vm[0].ref,
                           addr/4096UL,addr,1,1,&value)==PAL_VGA_LIVE_DONE);
                original[lane]=value;
                for(q=0;q<4u;++q) assert(m.plane[q][wr]==original[q]);
                assert(!memcmp(latches,m.latch,4) && m.aperture_writes==writes+1 &&
                       m.aperture_reads==reads && m.io_count==ports);
                assert(pal_win31_vdd_context_byte(&s.context,&s.map,s.vm[0].ref,
                           addr/4096UL,addr,1,0,&value)==PAL_VGA_LIVE_DONE);
                assert(value==m.plane[lane][rr] && m.aperture_reads==reads+1 &&
                       m.aperture_writes==writes+1 && m.io_count==ports);
            }
        }
        /* Fresh real direct-grant ledger except final canonical group. */
        packed_coverage_setup(&s);
        for(p=0;p<16u;++p) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
        for(bank=1;bank<15u;++bank) native_owner_write(&s,0x3cd,bank,0);
        expect_out_closed=1;
        native_owner_write(&s,0x3cd,0x2f,0);
        for(p=0;p<12u;++p) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
    } else {
        coverage_setup(&s,et?4u:1u,et);
        native_owner_write(&s,0x3c4,0x0f02,1);
        native_owner_write(&s,0x3ce,0x0001,1);
        native_owner_write(&s,0x3ce,0x0003,1);
        native_owner_write(&s,0x3ce,0xff08,1);
        for(p=0;p<16u;++p) if(p!=skip) assert(pal_vdd_page_resolve_native(0xa0u+p,100));
        if(et) {
            native_owner_write(&s,0x3cd,0x11,0);
            assert(pal_vdd_page_resolve_native(0xa0u+skip,100));
            native_owner_write(&s,0x3cd,0x22,0);
            native_owner_write(&s,0x3cd,0x33,0);
            expect_out_closed=1; native_owner_write(&s,0x3cd,0,0);
        }
        if(text) {
            native_owner_write(&s,0x3ce,0x0e06,1);
            native_owner_write(&s,0x3c4,0x0204,1);
            native_owner_write(&s,0x3ce,0x1005,1);
            native_owner_write(&s,0x3c4,0x0b02,1);
            native_owner_write(&s,0x3ce,0x0204,1);
        } else {
            native_owner_write(&s,0x3c4,0x0e04,1);
            native_owner_write(&s,0x3ce,0x4005,1);
        }
    }
    ref=s.vm[0].ref; m.live_model=1;
    assert(pal_vga_coverage_clean(&s.owner_map.coverage,row));
    /* For aligned layouts the last odd row is not writable through
     * the routed aperture. Explicitly choose a reachable exact row
     * from the last clean group, using the immutable verified store. */
    assert(pal_vga_scratch_from_store(&s.context.scratch,s.owner_map.coverage.store,row));
    assert(pal_vga_owner_map_preview(&s.owner_map,page*4096UL,&s.context.scratch)==PAL_VGA_ADMIT_MEDIATE);
    assert(!pal_vga_owner_byte_ready(&s.owner_map,0xb0000UL,0));
    if(text) {
        unsigned long linear=s.bus.linear_b800;
        s.bus.linear_b800=0; /* absent optional mapping */
        assert(!pal_vga_owner_byte_ready(&s.owner_map,0xbffffUL,0) &&
               !pal_vga_owner_byte_ready(&s.owner_map,0xbffffUL,1));
        s.bus.linear_b800=linear;
    }
    /* Unqualified replace/read modes must not become a live byte.
     * These are real observed register writes; restore before use. */
    native_owner_write(&s,0x3ce,0x7f08,1);
    assert(!pal_vga_owner_byte_ready(&s.owner_map,
                   (text?0xb8000UL:0xa0000UL)+off,1));
    native_owner_write(&s,0x3ce,0xff08,1);
    native_owner_write(&s,0x3ce,text?0x1805:0x4805,1);
    assert(!pal_vga_owner_byte_ready(&s.owner_map,
                   (text?0xb8000UL:0xa0000UL)+off,0));
    native_owner_write(&s,0x3ce,text?0x1005:0x4005,1);
    for(p=0;p<4u;++p) {
        original[p]=want[p]=m.plane[p][row]; m.latch[p]=(rg_u8)(0x42u+p*17u);
    }
    memcpy(latches,m.latch,4);
    nv_owner_init(&s,&f,0);
    if(text) nv_store(nv_seg[RG_V86_DS],0xa5a5b800UL);
    nv_code.bytes[2]=(rg_u8)off; nv_code.bytes[3]=(rg_u8)(off>>8);
    reads=m.aperture_reads; writes=m.aperture_writes; ports=m.io_count; maps=route_maps;
    assert(nv_owner_run(&s,ref,page,0)==PAL_WIN31_PAGE_NATIVE_RETIRED);
    want[3]=0x57; if(text) want[1]=0x57;
    assert(nv_stores==1 && nv_get(0x24)==f.ip+5UL &&
           m.aperture_reads==reads && m.aperture_writes==writes+1 && m.io_count==ports &&
           !memcmp(latches,m.latch,4) && s.context.scratch.known==15u &&
           s.context.scratch.address==row && !memcmp(want,s.context.scratch.bytes,4) &&
           !pal_vga_coverage_clean(&s.owner_map.coverage,row) && !s.owner_map.exposed &&
           route_maps==maps);
    for(p=0;p<4u;++p) assert(m.plane[p][row]==want[p] &&
                 clients[0].bytes[p*size+row]==original[p]);
    /* Ordinary replace even byte updates only enabled even planes.
     * Then the exact same mediated page reads from the real bus. */
    if(text) {
        nv_owner_init(&s,&f,0); nv_store(nv_seg[RG_V86_DS],0xa5a5b800UL);
        nv_code.bytes[2]=0xfe; nv_code.bytes[3]=0x7f; nv_code.bytes[4]=0x29;
        assert(nv_owner_run(&s,ref,page,0)==PAL_WIN31_PAGE_NATIVE_RETIRED);
        want[0]=0x29; ++writes;
        assert(!memcmp(want,s.context.scratch.bytes,4) && m.plane[0][row]==0x29 &&
               m.plane[2][row]==original[2]);
    }
    readrow=et&&!text?2UL*16384UL+16383UL:row;
    nv_owner_init(&s,&f,1);
    if(text) nv_store(nv_seg[RG_V86_DS],0xa5a5b800UL);
    nv_code.bytes[2]=(rg_u8)off; nv_code.bytes[3]=(rg_u8)(off>>8);
    assert(nv_owner_run(&s,ref,page,0)==PAL_WIN31_PAGE_NATIVE_RETIRED);
    assert(nv_get(0x1c)==((f.gpr[RG_V86_AX]&0xffff00ffUL)|((unsigned long)m.plane[3][readrow]<<8)) &&
           nv_get(0x24)==f.ip+4UL && nv_stores==2 &&
           m.aperture_reads==reads+1 && m.aperture_writes==writes+1 && m.io_count==ports &&
           route_maps==maps && !memcmp(want,s.context.scratch.bytes,4));
    memcpy(latches,m.latch,4);
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    assert(clients[0].image.valid && clients[0].image.scratch_address==row &&
           !memcmp(clients[0].image.latches.bytes,latches,4));
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    for(p=0;p<4u;++p) assert(m.plane[p][row]==want[p] && m.latch[p]==latches[p]);
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts(text?"PASS: native-shaped B800 odd/even mediation, exact byte/plane mask, witness, real latch and switch":
              "PASS: native-shaped chain4 mediation, exact original bank and byte, witness, real latch and switch");
}
/* Traverse the actual Win386 C control entry, system allocation,
 * initial capture/restore, native I/O and owner page hook using the
 * new single startup composition. The hardware and VMM are mocks;
 * independent platform scope and public services are not supplied
 * by production code in this fixture. */
typedef struct RuntimeFixture {
    PAL_VddSelected selected;
    ET4K_OwnerMapState et_owner;
    ET4K_ExtRegisters extra;
    unsigned pages,et,allocs,free_count,deny_boot,deny_arm,route_checks,lifecycle_calls;
} RuntimeFixture;
static RuntimeFixture runtime_fixture;
static rg_u8 runtime_memory[MAX_VRAM];
static int runtime_attest(void *cookie,unsigned long vm,const PAL_VgaResourcePorts *p)
{
    RuntimeFixture *t=cookie;
    assert(vm==(t->selected.runtime.native.in_control==1u?0UL:100UL) && p->count==entry_ports.count);
    return 1;
}
static const PAL_VgaContextIo *runtime_board(void *cookie,const PAL_VgaPlaneIo *io,
                                              PAL_VgaOwnerMap *map)
{
    RuntimeFixture *t=cookie;
    if(t->et) {
        assert(et4k_context_init(&extended,io,t->pages*PAL_VGA_MEMORY_BYTES,&m,context_key));
        assert(et4k_owner_map_bind(map,&t->et_owner,&extended));
        return &extended.base;
    }
    base.io=io;
    assert(pal_vga_owner_map_bind_ibm(map,&base));
    return &base;
}
static unsigned long runtime_alloc(void *cookie,unsigned long pages,rg_u8 **linear)
{
    RuntimeFixture *t=cookie;
    assert(!t->allocs && pages*4096UL==t->pages*PAL_VGA_MEMORY_BYTES);
    ++t->allocs; memset(runtime_memory,0,pages*4096UL); *linear=runtime_memory;
    return 0x56780000UL;
}
static int runtime_free(void *cookie,unsigned long handle)
{
    RuntimeFixture *t=cookie;
    assert(handle==0x56780000UL && !t->free_count);
    ++t->free_count; return 1;
}
static int runtime_fence_scope(void *cookie,unsigned long current)
{
    RuntimeFixture *t=cookie;
    return t==&runtime_fixture && current==100UL && fence_scope;
}
static int runtime_boot_authorize(void *cookie,RG_VideoVmRef ref)
{
    RuntimeFixture *t=cookie;
    return !t->deny_boot && ref.handle==100UL && ref.generation==1UL;
}
static int runtime_routes(void *cookie,const RG_VideoVmRef *ref)
{
    RuntimeFixture *t=cookie;
    unsigned p;
    ++t->route_checks;
    assert(ref && rg_video_vm_physical(&t->selected.runtime.registry,*ref));
    for(p=0;p<32u;++p) assert(!route_pte[0][p] && !route_pte[1][p]);
    return !t->deny_arm;
}
static int runtime_switch_scope(void *cookie,PAL_VddSwitchOrigin type,
                                unsigned long vm,const PAL_VddControlFrame *f)
{
    (void)type; (void)f;
    return runtime_fence_scope(cookie,vm);
}
static int runtime_retire_scope(void *cookie,RG_VideoVmRef ref)
{
    return runtime_fence_scope(cookie,ref.handle) && nv_scope(0,ref);
}
static const PAL_Win31GuestBinding *runtime_lookup(void *cookie,RG_VideoVmRef ref)
{
    (void)cookie; (void)ref; return 0; /* no DOS VM in first-system fixture */
}
static unsigned runtime_lifecycle(void *cookie,const PAL_VddControlFrame *f)
{
    RuntimeFixture *t=cookie;
    ++t->lifecycle_calls;
    /* Test policy: never invent successful DOS VM/service behavior. */
    return f->eax==PAL_VM_CREATE?PAL_VDD_CONTROL_VETO:PAL_VDD_CONTROL_FATAL;
}
static void runtime_boot_tests(unsigned pages,int et)
{
    RuntimeFixture *t=&runtime_fixture;
    PAL_Win31VddRuntime *r=&t->selected.runtime;
    PAL_Win31VddRuntimeConfig cfg;
    unsigned i,p;
    unsigned long reads,writes,acc;
    for(i=0;i<3u;++i) {
        context_setup_profile_policy(pages,et,1,et);
        memset(t,0,sizeof(*t)); t->pages=pages; t->et=et;
        t->deny_boot=i==1u; t->deny_arm=i==2u;
        entry_reset(et);
        memset(&pal_vdd_control_context,0,sizeof(pal_vdd_control_context));
        memset(&pal_vdd_io_context,0,sizeof(pal_vdd_io_context));
        memset(&pal_vdd_switch_context,0,sizeof(pal_vdd_switch_context));
        owner_route_reset(); route_single=1; bus_model=1;
        bus_linear=0x500000UL; bus_b800_linear=0x600000UL; bus_maps=bus_b800_maps=0;
        memset(&cfg,0,sizeof(cfg)); cfg.ports=&entry_ports; cfg.attest=runtime_attest;
        cfg.cookie=t; cfg.board=runtime_board; cfg.system_extra=et?&t->extra:0;
        cfg.allocation.cookie=t; cfg.allocation.allocate=runtime_alloc;
        cfg.allocation.release=runtime_free; cfg.buffer=transfer_buf;
        cfg.size=sizeof(transfer_buf); cfg.initial_scratch=17;
        cfg.fence_scope=runtime_fence_scope; cfg.boot_authorize=runtime_boot_authorize;
        cfg.routes=runtime_routes; cfg.switch_scope=runtime_switch_scope;
        cfg.io_scope=runtime_fence_scope; cfg.lookup=runtime_lookup;
        cfg.client=&nv_io; cfg.retire_scope=runtime_retire_scope; cfg.lifecycle=runtime_lifecycle;
        assert(pal_win31_vdd_runtime_bind(r,&pal_vdd_control_context,&pal_vdd_io_context,
                   &pal_vdd_switch_context,&pal_vdd_page_route,&cfg));
        reads=m.aperture_reads; writes=m.aperture_writes;
        assert(entry_control(PAL_VM_SYS_CRITICAL_INIT,0)==PAL_VDD_CONTROL_OK &&
               !entry_systems && !entry_versions && !t->allocs && !bus_maps &&
               entry_assigned && !entry_pages && !r->system.entry.ref.handle);
        assert(entry_control(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_OK &&
               entry_pages==32 && t->allocs==1 && r->prepared && !r->booted &&
               !r->system.image.valid && r->registry.system==&r->system.entry &&
               bus_maps==1 && bus_b800_maps==1 && !pal_vdd_page_route.map &&
               m.aperture_reads==reads && m.aperture_writes==writes);
        assert(entry_control(PAL_VM_INIT_COMPLETE,100)==PAL_VDD_CONTROL_OK);
        if(i) {
            assert(entry_control(PAL_VM_SYS_VM_INIT,100)==PAL_VDD_CONTROL_FATAL &&
                   r->failed && !r->booted && !pal_vdd_page_route.map && !pal_vdd_io_context.map);
            if(i==1u) assert(m.aperture_reads==reads && m.aperture_writes==writes);
            else assert(r->map.phase==RG_MAP_FAULT && t->route_checks==1);
            continue;
        }
        assert(entry_control(PAL_VM_SYS_VM_INIT,100)==PAL_VDD_CONTROL_OK &&
               r->booted && r->system.image.valid && r->context.scratch.known==15u &&
               r->bus.phase==PAL_VDD_BUS_IDLE && t->route_checks==1 &&
               rg_video_map_physical(&r->map,r->system.entry.ref) &&
               pal_vdd_page_route.map==&r->map && pal_vdd_io_context.map==&r->map);
        for(p=0;p<4u;++p) assert(!memcmp(runtime_memory+p*pages*BANK_SIZE,
                                      m.plane[p],pages*BANK_SIZE));
        /* Actual registered owner I/O adapter and direct page hook,
         * not an artificial grant by the startup test. */
        acc=0xaabbcc00UL;
        assert(pal_vdd_io_dispatch_native(&acc,100,PAL_WIN31_IO_BYTE_IN,0x3cc) &&
               acc==(0xaabbcc00UL|m.misc));
        acc=0x0604; assert(pal_vdd_io_dispatch_native(&acc,100,PAL_WIN31_IO_WORD_OUT,0x3c4));
        acc=0x0005; assert(pal_vdd_io_dispatch_native(&acc,100,PAL_WIN31_IO_WORD_OUT,0x3ce));
        acc=0x0506; assert(pal_vdd_io_dispatch_native(&acc,100,PAL_WIN31_IO_WORD_OUT,0x3ce));
        if(et) { acc=0; assert(pal_vdd_io_dispatch_native(&acc,100,PAL_WIN31_IO_BYTE_OUT,0x3cd)); }
        assert(pal_vdd_page_resolve_native(0xa0,100) && route_maps==1 && route_pte[0][0]==0xa0007UL);
        assert(entry_control(PAL_VM_CREATE,101)==PAL_VDD_CONTROL_VETO && t->lifecycle_calls==1);
        assert(rg_video_map_ready(&r->map));
    }
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    memset(&pal_vdd_control_context,0,sizeof(pal_vdd_control_context));
    memset(&pal_vdd_io_context,0,sizeof(pal_vdd_io_context));
    memset(&pal_vdd_switch_context,0,sizeof(pal_vdd_switch_context));
    puts("PASS: composed selected-VDD startup through actual control entry, resident allocation/VRAM restore, route publication, native owner I/O/page and boot/arm refusal");
}
static void native_owner_instruction(unsigned pages,int et)
{
    SwitchTest s;
    RG_V86Frame f;
    RG_VideoVmRef ref,stale;
    PAL_VgaScratchCoverage coverage;
    PAL_VgaScratchShadow shadow;
    rg_u8 saved[sizeof(nv_frame)],latch[4],old[4],physical;
    rg_offset row=(rg_offset)pages*BANK_SIZE-1UL;
    unsigned p,i,maps,closes;
    unsigned long reads,writes,ports,active;
    nv_owner_setup(&s,pages,et); ref=s.vm[0].ref;
    coverage=s.owner_map.coverage; shadow=s.context.scratch;
    active=s.owner_map.exposed; maps=route_maps; closes=fence_closes;
    reads=m.aperture_reads; writes=m.aperture_writes; ports=m.io_count;
    /* Pure forecast/owner preflight: no grant, dirty, frame or
     * physical side effect, even if another direct page is mapped. */
    for(i=0;i<9u;++i) {
        unsigned long page=0xaf;
        stale=ref; nv_owner_init(&s,&f,0);
        switch(i) {
        case 0: ++stale.generation; break;
        case 1: nv_scope_ok=0; break;
        case 2: nv_vm=101; break;
        case 3: nv_open=1; break;
        case 4: nv_bad_alias=1; break;
        case 5: nv_store(0x2c,f.flags|0x10000UL); break;
        case 6: nv_code.bytes[3]=0xef; break;
        case 7: nv_code.bytes[0]=0xa3; break;
        default: page=0xa0; break; /* pure DIRECT, not a mediation */
        }
        memcpy(saved,nv_frame,sizeof(saved));
        assert(nv_owner_run(&s,stale,page,0)!=PAL_WIN31_PAGE_NATIVE_RETIRED);
        assert(!nv_stores && !memcmp(saved,nv_frame,sizeof(saved)) &&
               m.aperture_reads==reads && m.aperture_writes==writes && m.io_count==ports &&
               route_maps==maps && fence_closes==closes && s.owner_map.exposed==active &&
               !memcmp(coverage.dirty,s.owner_map.coverage.dirty,sizeof(coverage.dirty)) &&
               s.context.scratch.known==shadow.known && s.context.scratch.address==shadow.address &&
               !memcmp(s.context.scratch.bytes,shadow.bytes,4u) && rg_video_map_ready(&s.map));
    }
    /* Real mode-1 write to last clean witness: snapshot old latches
     * using the actual live byte engine, exactly one guest write and
     * exactly one IP publication, no physical mapping fallthrough. */
    native_owner_write(&s,0x3ce,0x0105,1);
    for(p=0;p<4u;++p) {
        old[p]=m.plane[p][row]; m.latch[p]=latch[p]=(rg_u8)(0x23u+p*41u);
    }
    nv_owner_init(&s,&f,0); memcpy(saved,nv_frame,sizeof(saved)); saved[0x24]=5;
    reads=m.aperture_reads; writes=m.aperture_writes;
    assert(nv_owner_run(&s,ref,0xaf,0)==PAL_WIN31_PAGE_NATIVE_RETIRED);
    assert(nv_stores==1 && !memcmp(saved,nv_frame,sizeof(saved)) &&
           m.aperture_reads==reads+12 && m.aperture_writes==writes+14 &&
           !s.owner_map.exposed && s.context.scratch.known==15u &&
           s.context.scratch.address==row && !memcmp(s.context.scratch.bytes,latch,4u) &&
           !memcmp(m.latch,latch,4u) && route_maps==maps && rg_video_map_ready(&s.map));
    for(p=0;p<4u;++p)
        assert(m.plane[p][row]==latch[p] && clients[0].bytes[p*(row+1UL)+row]==old[p]);
    for(p=0;p<32u;++p) assert(!route_pte[0][p] && !route_pte[1][p]);
    /* Actual read through read bank, AH, authorized RF only, IP last.
     * The native code witness and frame checks are shared with private
     * retirement. A different native instruction is initialized here. */
    nv_owner_init(&s,&f,1); nv_store(0x2c,f.flags|0x10000UL);
    physical=m.plane[m.gc[4]&3u][65535UL];
    memcpy(saved,nv_frame,sizeof(saved)); saved[0x24]=4;
    saved[0x1d]=physical; saved[0x2e]=2;
    reads=m.aperture_reads; writes=m.aperture_writes;
    assert(nv_owner_run(&s,ref,0xaf,1)==PAL_WIN31_PAGE_NATIVE_RETIRED);
    assert(nv_stores==3 && !memcmp(saved,nv_frame,sizeof(saved)) &&
           m.aperture_reads==reads+1 && m.aperture_writes==writes && route_maps==maps);
    for(p=0;p<4u;++p) latch[p]=m.plane[p][65535UL];
    assert(!memcmp(m.latch,latch,4u));
    /* Actual native-shaped IP/register publication followed by the
     * ordinary switch/capture path sees correct witness and latches. */
    assert(switch_focus(&s,101,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    assert(clients[0].image.valid && clients[0].image.scratch_address==row &&
           !memcmp(clients[0].image.latches.bytes,latch,4u));
    for(p=0;p<4u;++p)
        assert(clients[0].bytes[p*(row+1UL)+row]==(rg_u8)(0x23u+p*41u));
    assert(switch_focus(&s,100,0)==PAL_SWITCH_ACCEPTED && switch_deliver(&s));
    for(p=0;p<4u;++p)
        assert(m.plane[p][row]==(rg_u8)(0x23u+p*41u) && m.latch[p]==latch[p]);
    puts("PASS: physical native MOV transaction, pure MEDIATE admission, exact write/read retirement, actual latch/witness switch");
    /* Mutate real code/frame, stable-address PFNs or current scope
     * INSIDE the VMM closure; no guest aperture byte follows. */
    for(i=0;i<6u;++i) {
        nv_owner_setup(&s,pages,et); ref=s.vm[0].ref;
        nv_owner_init(&s,&f,0); nv_mutation=i; nv_close_hook=nv_mutate;
        reads=m.aperture_reads; writes=m.aperture_writes; ports=m.io_count; maps=route_maps;
        assert(nv_owner_run(&s,ref,0xaf,0)==PAL_WIN31_PAGE_TERMINAL);
        assert(!nv_stores && m.aperture_reads==reads && m.aperture_writes==writes && m.io_count==ports &&
               s.bus.phase==PAL_VDD_BUS_FAULT && !s.context.scratch.known &&
               s.map.phase==RG_MAP_FAULT && !rg_video_map_physical(&s.map,ref) &&
               !rg_video_map_guest(&s.map,s.vm[1].ref) && route_maps==maps);
    }
    /* Change the same evidence only AFTER the real original-map
     * write. There was one event, but never client publication,
     * retry, implicit recovery or fallback physical grant. */
    for(i=0;i<6u;++i) {
        nv_owner_setup(&s,pages,et); ref=s.vm[0].ref;
        nv_owner_init(&s,&f,0); nv_mutation=i; nv_mem_hook=nv_mutate;
        writes=m.aperture_writes; maps=route_maps;
        assert(nv_owner_run(&s,ref,0xaf,0)==PAL_WIN31_PAGE_TERMINAL);
        assert(!nv_stores && m.aperture_writes==writes+1 &&
               s.bus.phase==PAL_VDD_BUS_FAULT && s.map.phase==RG_MAP_FAULT &&
               !s.owner_map.valid && !s.context.scratch.known);
        assert(nv_owner_run(&s,ref,0xaf,0)!=PAL_WIN31_PAGE_NATIVE_RETIRED);
        assert(!pal_vdd_page_resolve_native(0xaf,100) && m.aperture_writes==writes+1 && route_maps==maps);
    }
    /* Even after the mode-1 dump has begun, code loss must not
     * forward the original guest byte. Complete the bounded repair
     * and replay under the still-valid hardware fence, then quarantine. */
    nv_owner_setup(&s,pages,et); ref=s.vm[0].ref;
    native_owner_write(&s,0x3ce,0x0105,1);
    nv_owner_init(&s,&f,0); nv_mutation=0; nv_mem_hook=nv_mutate;
    for(p=0;p<4u;++p) { old[p]=m.plane[p][row]; latch[p]=m.latch[p]; }
    reads=m.aperture_reads; writes=m.aperture_writes;
    assert(nv_owner_run(&s,ref,0xaf,0)==PAL_WIN31_PAGE_TERMINAL);
    assert(!nv_stores && m.aperture_reads==reads+12 && m.aperture_writes==writes+13 &&
           s.map.phase==RG_MAP_FAULT && s.bus.phase==PAL_VDD_BUS_FAULT);
    for(p=0;p<4u;++p) assert(m.plane[p][row]==old[p] && m.latch[p]==latch[p]);
    /* Dropped IP store after a real write, dropped AH store after a
     * real read, and scope/code loss during an otherwise successful
     * AH store: never advance IP after a failed intermediate store. */
    for(i=0;i<4u;++i) {
        nv_owner_setup(&s,pages,et); ref=s.vm[0].ref;
        nv_owner_init(&s,&f,i!=0u);
        if(i<2u) nv_bad_store=1;
        else { nv_mutation=i==2u?4u:0u; nv_store_hook=nv_mutate; }
        reads=m.aperture_reads; writes=m.aperture_writes; maps=route_maps;
        assert(nv_owner_run(&s,ref,0xaf,0)==PAL_WIN31_PAGE_TERMINAL);
        assert(nv_stores==1 && nv_get(0x24)==f.ip &&
               m.aperture_writes==writes+(i==0u) && m.aperture_reads==reads+(i!=0u) &&
               s.map.phase==RG_MAP_FAULT && s.bus.phase==PAL_VDD_BUS_FAULT &&
               !s.context.scratch.known && route_maps==maps);
    }
    /* Write with authorized RF: flags are first and failure must
     * suppress IP. An actual IP store followed by a final scope
     * loss is still terminal, even though IP already advanced. */
    nv_owner_setup(&s,pages,et); ref=s.vm[0].ref;
    nv_owner_init(&s,&f,0); nv_store(0x2c,f.flags|0x10000UL); nv_bad_store=1;
    writes=m.aperture_writes;
    assert(nv_owner_run(&s,ref,0xaf,1)==PAL_WIN31_PAGE_TERMINAL);
    assert(nv_stores==1 && nv_get(0x2c)==(f.flags|0x10000UL) && nv_get(0x24)==f.ip &&
           m.aperture_writes==writes+1 && s.map.phase==RG_MAP_FAULT);
    nv_owner_setup(&s,pages,et); ref=s.vm[0].ref;
    nv_owner_init(&s,&f,0); nv_mutation=4; nv_store_hook=nv_mutate;
    writes=m.aperture_writes;
    assert(nv_owner_run(&s,ref,0xaf,0)==PAL_WIN31_PAGE_TERMINAL);
    assert(nv_stores==1 && nv_get(0x24)==f.ip+5UL && m.aperture_writes==writes+1 &&
           s.map.phase==RG_MAP_FAULT && s.bus.phase==PAL_VDD_BUS_FAULT);
    switch_mock=0; route_mode=bus_model=0; fence_reset();
    puts("PASS: physical native MOV fence/snapshot/event/publication failures, exact PFNs and code, terminal map/bus quarantine and no retry");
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
        {
            RG_V86Frame f,saved,wanted;
            RG_VideoVmRef stale_ref=b;
            V86Code code;
            unsigned prior_calls=map.calls;
            v86_frame(&f,&code);
            f.seg[RG_V86_DS]=0xa000;
            code.bytes[0]=0xc6; code.bytes[1]=0x06; code.bytes[2]=0x37;
            code.bytes[3]=0x12; code.bytes[4]=0x57; code.size=5;
            saved=f;
            stale_ref.generation+=1;
            assert(pal_win31_page_instruction(&mapping,io_lookup,&map,stale_ref,0xa1,&f,v86_fetch,&code)==PAL_WIN31_PAGE_DENIED);
            assert(!code.calls && map.calls==prior_calls);
            assert(pal_win31_page_instruction(&mapping,io_lookup,&map,a,0xa1,&f,v86_fetch,&code)==PAL_WIN31_PAGE_NEEDS_PHYSICAL);
            assert(!code.calls && map.calls==prior_calls);
            assert(pal_win31_page_instruction(&mapping,io_lookup,&map,b,0xa0,&f,v86_fetch,&code)==PAL_WIN31_PAGE_BAD_FRAME);
            assert(map.calls==prior_calls && !memcmp(&saved,&f,sizeof(f)));
            f.seg[RG_V86_CS]=0xa000; code.calls=0;
            assert(pal_win31_page_instruction(&mapping,io_lookup,&map,b,0xa1,&f,v86_fetch,&code)==PAL_WIN31_PAGE_UNSUPPORTED);
            assert(!code.calls && map.calls==prior_calls);
            f=saved; wanted=f; wanted.ip+=5;
            assert(pal_win31_page_instruction(&mapping,io_lookup,&map,b,0xa1,&f,v86_fetch,&code)==PAL_WIN31_PAGE_RETIRED);
            assert(!memcmp(&f,&wanted,sizeof(f)) && map.calls==prior_calls+1);
            assert(clients[1].bytes[3UL*pages*BANK_SIZE+(et?0x48dUL:0x1234UL)]==0x57);
            assert(!memcmp(&before,&clients[1].image.latches,sizeof(before)));
            f=saved; code.bytes[0]=0x8a; code.bytes[1]=0x26; code.size=4;
            wanted=f; wanted.ip+=4; wanted.gpr[RG_V86_AX]=(wanted.gpr[RG_V86_AX]&0xffff00ffUL)|0x5700UL;
            assert(pal_win31_page_instruction(&mapping,io_lookup,&map,b,0xa1,&f,v86_fetch,&code)==PAL_WIN31_PAGE_RETIRED);
            assert(!memcmp(&f,&wanted,sizeof(f)) && map.calls==prior_calls+2);
            f=saved; code.bytes[0]=0xc6; code.bytes[1]=0x06; code.bytes[4]=0xd3; code.size=5;
            assert(pal_win31_page_instruction(&mapping,io_lookup,&map,b,0xa1,&f,v86_fetch,&code)==PAL_WIN31_PAGE_RETIRED);
            assert(clients[1].bytes[3UL*pages*BANK_SIZE+(et?0x48dUL:0x1234UL)]==0xd3);
        }
        native_private_test(&mapping,&map,b,3UL*pages*BANK_SIZE+(et?0x48dUL:0x1234UL));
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
        RG_V86Frame f,saved;
        V86Code code;
        v86_frame(&f,&code); saved=f;
        code.bytes[0]=0xa0; code.bytes[1]=0x37; code.bytes[2]=0x12; code.size=3;
        clients[1].fail_read=1;
        assert(pal_win31_page_instruction(&mapping,io_lookup,&map,b,0xa1,&f,v86_fetch,&code)==PAL_WIN31_PAGE_IMAGE_FAULT);
        assert(!memcmp(&f,&saved,sizeof(f)));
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

/* Real session lifecycle through resident startup and control entry,
 * reusing the earlier firmware seed fixture, not a fabricated image. */
static PAL_VddGuestRecord life_guest;
static PAL_VgaTextSeed life_seed;
static ET4K_ExtRegisters life_guest_extra,life_seed_extra;
static PAL_VgaTextBios life_bios;
static rg_u8 life_memory[MAX_VRAM];
static unsigned life_allocs,life_frees,life_bad_bios,life_no_seed,life_free_failures;
static unsigned long life_alloc(void *cookie,unsigned long n,rg_u8 **linear)
{
    RuntimeFixture *t=cookie;
    assert(n*4096UL==t->pages*PAL_VGA_MEMORY_BYTES);
    ++life_allocs;
    *linear=life_allocs==1?runtime_memory:life_memory;
    memset(*linear,0,n*4096UL);
    return life_allocs==1?0x1000UL:0x2000UL;
}
static int life_release(void *cookie,unsigned long h)
{
    assert(cookie==&runtime_fixture && h==0x2000UL);
    if(life_free_failures) {
        --life_free_failures;
        return 0;
    }
    ++life_frees; return 1;
}
static int life_scope(void *cookie,const PAL_VddControlFrame *f)
{
    assert(cookie==&runtime_fixture && f->ebx==101UL);
    return fence_scope!=0;
}
static int life_start_bios(void *cookie,RG_VideoVmRef ref,PAL_VgaTextBios *out)
{
    assert(cookie==&runtime_fixture && ref.handle==100);
    if(life_no_seed) return PAL_VDD_FIRMWARE_UNAVAILABLE;
    *out=life_bios; return PAL_VDD_FIRMWARE_TEXT;
}
/* Guest 101 is being created while the system VM owns low memory.
 * Monitor the complete guest page, including both slice boundaries. */
#define LIFE_HIGH 0x84000000UL
static rg_u8 life_page[4096],life_expected[4096];
static unsigned life_stores,switched_test,switched_active;
enum { SW_OK=1,SW_WRONG,SW_UNOWNED,SW_TAG,SW_LOW,SW_CHANGE,SW_LOST,SW_CORRUPT,
       SW_MATCH,SW_MISMATCH,SW_ONE,SW_ROSTER,SW_REENTRY,SW_CONTEXT,SW_FRAME,
       SW_BOOT,SW_LAST=SW_BOOT };
static int instance_scope(void *cookie,unsigned long vm)
{
    return cookie==&runtime_fixture && fence_scope && vm==vap_current;
}
static int life_owned(void *cookie,RG_VideoVmRef ref)
{
    assert(cookie==&runtime_fixture && ref.handle==101 &&
           ref.generation==life_guest.storage.entry.ref.generation);
    return switched_active && switched_test!=SW_UNOWNED;
}
void PAL_LIFE_CALL pal_vdd_instance_byte(unsigned long a,unsigned value)
{
    assert(switched_active && nv_vm==101 && value<=255u);
    a-=LIFE_HIGH;
    assert((a>=0x449 && a<=0x466) || (a>=0x484 && a<=0x48a));
    life_page[a]=(rg_u8)value;
    ++life_stores;
    if(switched_test==SW_LOST) nv_vm=100;
    if(switched_test==SW_CORRUPT) life_page[a]^=1;
}
static unsigned long life_high(unsigned long vm)
{
    assert(vm==100 || vm==101);
    return vm==100?NV_HIGH:LIFE_HIGH;
}
static int life_pte(unsigned long a,unsigned long *pte)
{
    if(switched_test && !switched_active && !a && !runtime_fixture.selected.runtime.booted) {
        *pte=switched_test==SW_BOOT?0x12007UL:0x10007UL;
        return 1;
    }
    if(switched_active && (a==NV_HIGH || a==LIFE_HIGH || !a)) {
        unsigned long frame=(switched_test==SW_FRAME ||
            (switched_test==SW_CHANGE && life_stores))?0x12000UL:0x10000UL;
        if(a==NV_HIGH) *pte=frame|(switched_test==SW_TAG?0xa00UL:0x20UL);
        else *pte=(!a && switched_test==SW_LOW)?0x11007UL:frame|7UL;
        return 1;
    }
    if(a==NV_HIGH || a==LIFE_HIGH) {
        *pte=(a==NV_HIGH || life_bad_bios==1)?0x10007UL:0x11007UL;
        return 1;
    }
    return nv_pte(a,pte);
}
static rg_u8 life_read(unsigned long a)
{
    if(a>=LIFE_HIGH && a<LIFE_HIGH+4096UL) return life_page[a-LIFE_HIGH];
    return nv_read(a);
}
static int life_current_scope(void *cookie,unsigned long vm)
{
    return cookie==&runtime_fixture && vm==vap_current && fence_scope;
}
static unsigned public_deny,public_policy,public_messages,public_query;
static int public_scope(void *cookie,PAL_Win31VddService service,const PAL_VddControlFrame *f)
{
    assert(cookie==&runtime_fixture && service<PAL_VDD_SERVICE_COUNT && f);
    return !public_deny;
}
static int public_vm_policy(void *cookie,RG_VideoVmRef ref,PAL_Win31VddService op,unsigned long value)
{
    assert(cookie==&runtime_fixture && ref.handle==101);
    assert((op==PAL_VDD_PIF_STATE && value==0x7654UL) ||
           (op==PAL_VDD_SET_VM_TYPE && value<=1));
    ++public_policy; return 1;
}
static int public_time(void *cookie,RG_VideoVmRef ref,unsigned long *v)
{
    assert(cookie==&runtime_fixture && ref.handle==101);
    *v=0xfedcba98UL; return 1;
}
static unsigned long public_grab(void *cookie)
{
    assert(cookie==&runtime_fixture);
    return 0x345600UL;
}
static int public_message(void *cookie,RG_VideoVmRef ref,PAL_Win31VddService op,
                          const PAL_VddControlFrame *f,unsigned long *a,unsigned long *b)
{
    assert(cookie==&runtime_fixture && ref.handle==101 &&
           op>=PAL_VDD_MSG_CLEAR && op<=PAL_VDD_MSG_CURSOR);
    assert(f->ebx==101);
    ++public_messages; *a=80; *b=25; return 1;
}
static int public_access(void *cookie,RG_VideoVmRef ref)
{
    assert(cookie==&runtime_fixture && ref.handle==100);
    ++public_query; return 1;
}
/* Fake VM-time and change-check endpoints for the real session/dispatch path.
 * Reuse the same timer handle to expose cancellations based on handle alone. */
static unsigned update_arms,update_cancels,update_checks,update_boosts;
static int update_arm_ok,update_check_ok;
static unsigned long update_arm(void *cookie,RG_VideoVmRef ref,unsigned long ticket,unsigned ms)
{
    assert(cookie==&runtime_fixture && ref.handle==101 && ticket && (ms==5 || ms==40));
    assert(ref.generation==life_guest.storage.entry.ref.generation);
    ++update_arms;
    if(!update_arm_ok) return 0;
    return ms==5?23UL:24UL;
}
static void update_cancel(void *cookie,unsigned long timer)
{
    assert(cookie==&runtime_fixture && (timer==23 || timer==24) && !life_guest.update_ticket);
    ++update_cancels;
}
static PAL_VddTextPair text_pair;
static unsigned update_frames;
static unsigned long frame_ticket;
static PAL_VddTextFrame delivered_frame;
static PAL_VddGuestRecord *queue_guest=&life_guest;
static unsigned long queued_post,sent_post;
static unsigned use_shell,send_ok;
void PAL_LIFE_CALL pal_display_queue(unsigned long vm,unsigned long ticket)
{
    assert(vm==100 && ticket && queue_guest->display_ticket==ticket);
    queued_post=ticket;
}
int PAL_LIFE_CALL pal_display_send(unsigned long vm,unsigned long ticket,unsigned long boost)
{
    assert(vm==101 && ticket==queued_post && (boost==0 || boost==0x200000UL));
    sent_post=ticket;
    return send_ok;
}
static int update_check(void *cookie,RG_VideoVmRef ref,int boosted,
                        const PAL_VddTextFrame *frame,unsigned long ticket)
{
    assert(cookie==&runtime_fixture && ref.generation==life_guest.storage.entry.ref.generation);
    assert(!life_guest.update_ticket && !life_guest.update_timer);
    ++update_checks;
    update_boosts+=boosted;
    assert((frame!=0)==(ticket!=0));
    if(frame && update_check_ok) {
        ++update_frames;
        delivered_frame=*frame;
        frame_ticket=ticket;
        if(use_shell) return pal_win31_vdd_queue_frame(&runtime_fixture.selected.runtime.session,
                                                       ref,ticket,boosted);
    }
    return update_check_ok;
}
static const PAL_VddUpdateOps update_ops={update_arm,update_cancel,update_check};

static int run_update(PAL_VddSession *s,RG_VideoVmRef ref)
{
    assert(pal_win31_vdd_update_hint(s,ref));
    return pal_win31_vdd_update_timeout(s,ref,life_guest.update_ticket);
}
static int fail_font_read(void *cookie,rg_offset offset,rg_u8 *data,unsigned n)
{
    (void)cookie;
    if(offset>=life_guest.storage.store.capacity/2UL) return 0;
    memcpy(data,life_memory+offset,n);
    return 1;
}
static void windowed_update_tests(PAL_VddControlFrame *f)
{
    PAL_VddSession *s=&runtime_fixture.selected.runtime.session;
    RG_VideoVmRef ref=life_guest.storage.entry.ref;
    PAL_VddControlFrame before=*f;
    unsigned long first,second;
    RG_VideoStore *store=&life_guest.storage.store;
    int (*read_store)(void *,rg_offset,rg_u8 *,unsigned)=store->read;
    PAL_VgaLatchImage latches=life_guest.storage.image.latches;
    const PAL_VddUpdateOps *saved=s->config.updates;
    s->config.updates=0;
    assert(!pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,f));
    s->config.updates=saved;
    update_frames=0;
    update_arms=update_cancels=update_checks=update_boosts=0;
    update_check_ok=1; update_arm_ok=0;
    assert(!pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,f));
    assert(!life_guest.update_ticket && !life_guest.polls_left);
    update_arm_ok=1;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,f));
    first=life_guest.update_ticket;
    assert(first && life_guest.polls_left==4);
    assert(pal_win31_vdd_update_poll(s,ref,2) && life_guest.polls_left==4);
    vap_current=100;
    assert(pal_win31_vdd_update_poll(s,ref,1) && life_guest.polls_left==4);
    vap_current=101;
    assert(pal_win31_vdd_update_poll(s,ref,1) && life_guest.polls_left==3);
    assert(pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,f));
    assert(update_arms==2 && life_guest.update_ticket==first && life_guest.polls_left==3);
    assert(pal_win31_vdd_update_poll(s,ref,0x11) && pal_win31_vdd_update_poll(s,ref,1));
    assert(!update_checks && !update_cancels);
    assert(pal_win31_vdd_update_poll(s,ref,0x11));
    assert(update_checks==1 && update_boosts==1 && update_cancels==1);
    assert(!memcmp(latches.bytes,life_guest.storage.image.latches.bytes,sizeof(latches.bytes)));
    assert(update_frames==1 && frame_ticket==first && delivered_frame.cells[0]=='Z');
    assert(pal_win31_vdd_display_complete(s,ref,first,1));
    assert(pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,f));
    second=life_guest.update_ticket;
    assert(second!=first && pal_win31_vdd_update_timeout(s,ref,first));
    assert(life_guest.update_ticket==second && life_guest.polls_left==4);
    assert(pal_win31_vdd_update_timeout(s,ref,second));
    assert(pal_win31_vdd_update_timeout(s,ref,second) && pal_win31_vdd_update_poll(s,ref,1));
    assert(update_checks==2 && update_boosts==1 && update_cancels==1 && update_frames==1);
    /* Off-page writes and selecting a CRTC register do not change this page. */
    assert(pal_vga_guest_vm_write(&life_guest.storage.guest,0xb9000UL,'T')==PAL_VGA_GUEST_OK);
    assert(pal_vga_guest_vm_out(&life_guest.storage.guest,0x3d4,1,15)==PAL_VGA_GUEST_OK);
    assert(run_update(s,ref) && update_frames==1);
    assert(pal_vga_guest_vm_write(&life_guest.storage.guest,0xb8f9eUL,'X')==PAL_VGA_GUEST_OK);
    assert(pal_vga_guest_vm_write(&life_guest.storage.guest,0xb8f9fUL,0x2a)==PAL_VGA_GUEST_OK);
    assert(run_update(s,ref) && update_frames==2 && delivered_frame.cells[3998]=='X' &&
           delivered_frame.cells[3999]==0x2a);
    assert(!pal_win31_vdd_display_complete(s,ref,first,1));
    /* Move cursor while this delivery is outstanding. Its acknowledgment
     * can only promote the frozen frame, never the newer guest state. */
    assert(pal_vga_guest_vm_out(&life_guest.storage.guest,0x3d4,2,0x030f)==PAL_VGA_GUEST_OK);
    assert(run_update(s,ref) && update_frames==2);
    assert(pal_win31_vdd_display_complete(s,ref,frame_ticket,1));
    assert(run_update(s,ref) && update_frames==3 && delivered_frame.cursor[3]==3);
    assert(pal_win31_vdd_display_complete(s,ref,frame_ticket,0));
    assert(run_update(s,ref) && update_frames==4);
    assert(pal_win31_vdd_display_complete(s,ref,frame_ticket,1));
    assert(run_update(s,ref) && update_frames==4);
    /* A page flip requires a different layout. Refuse until it is supported. */
    assert(pal_vga_guest_vm_out(&life_guest.storage.guest,0x3d4,2,0x080c)==PAL_VGA_GUEST_OK);
    assert(!run_update(s,ref) && !life_guest.display_ticket);
    assert(pal_vga_guest_vm_out(&life_guest.storage.guest,0x3d4,2,0x000c)==PAL_VGA_GUEST_OK);
    assert(run_update(s,ref) && update_frames==4);
    store->read=fail_font_read;
    assert(!run_update(s,ref) && !life_guest.display_ticket && update_frames==4);
    store->read=read_store;
    if(life_guest.extra) {
        life_guest_extra.crtc32_37[1]^=1;
        assert(!run_update(s,ref));
        life_guest_extra.crtc32_37[1]^=1;
    }
    assert(run_update(s,ref) && update_frames==4);
    update_check_ok=0;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,f));
    assert(!pal_win31_vdd_update_timeout(s,ref,life_guest.update_ticket));
    assert(!life_guest.update_ticket);
    update_check_ok=1;
    assert(pal_vga_guest_vm_write(&life_guest.storage.guest,0xb8000UL,'A')==PAL_VGA_GUEST_OK);
    use_shell=1;
    send_ok=0;
    assert(run_update(s,ref) && queued_post==life_guest.display_ticket);
    vap_current=100;
    pal_display_event_native(100,queued_post);
    assert(sent_post==queued_post && !life_guest.display_ticket);
    vap_current=101;
    send_ok=1;
    assert(run_update(s,ref));
    vap_current=100;
    pal_display_event_native(100,queued_post);
    assert(sent_post==queued_post && life_guest.display_ticket==queued_post);
    pal_display_done_native(queued_post,0);
    assert(!life_guest.display_ticket);
    vap_current=101;
    assert(run_update(s,ref));
    vap_current=100;
    pal_display_event_native(100,queued_post);
    pal_display_done_native(queued_post,1);
    assert(!life_guest.display_ticket && life_guest.acknowledged);
    vap_current=101;
    assert(run_update(s,ref) && update_frames==7);
    assert(pal_vga_guest_vm_write(&life_guest.storage.guest,0xb8000UL,'B')==PAL_VGA_GUEST_OK);
    assert(run_update(s,ref) && life_guest.display_ticket && update_frames==8);
    use_shell=0;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,f));
    assert(!memcmp(f,&before,sizeof(before)));
}

static unsigned selected_entry(unsigned long msg,unsigned long vm);

/* Exercise the public mode transition, real text store and real session
 * delivery callbacks. Forty ms is an arbitrary test cadence. */
static void ordinary_update_tests(PAL_VddControlFrame f)
{
    PAL_VddSession *s=&runtime_fixture.selected.runtime.session;
    PAL_VddGuestRecord *g=&life_guest;
    RG_VideoVmRef ref=g->storage.entry.ref;
    unsigned old_cancels=update_cancels,old_frames=update_frames,i;
    unsigned long normal,early;
    int (*reader)(void *,rg_offset,rg_u8 *,unsigned)=g->storage.store.read;

    s->config.ordinary_ms=40;
    f.eax=1;
    vap_current=101;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_SET_VM_TYPE,&f));
    normal=g->update_ticket;
    assert(normal && g->update_timer==24 && !g->polls_left);
    for(i=0;i<4;++i) assert(pal_win31_vdd_update_poll(s,ref,1));
    assert(g->update_ticket==normal);
    update_arm_ok=0;
    assert(!pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,&f));
    assert(g->update_ticket==normal && g->update_timer==24);
    update_arm_ok=1;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,&f));
    early=g->update_ticket;
    assert(early!=normal && g->update_timer==23 && update_cancels==old_cancels+1);
    assert(pal_win31_vdd_update_timeout(s,ref,normal) && g->update_ticket==early);
    use_shell=1; send_ok=1;
    for(i=0;i<4;++i) assert(pal_win31_vdd_update_poll(s,ref,0x11));
    assert(queued_post==early && g->display_ticket==early && !g->update_timer);
    assert(pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,&f) && !g->update_timer);
    vap_current=100;
    pal_display_event_native(100,early); pal_display_done_native(early,1);
    assert(g->acknowledged && g->update_timer==24);
    vap_current=101;
    /* An unchanged ordinary check schedules another without queuing a frame. */
    normal=g->update_ticket;
    assert(pal_win31_vdd_update_timeout(s,ref,normal));
    assert(normal!=g->update_ticket && g->update_timer==24 && update_frames==old_frames+1);
    /* Write and observe it without another hint. */
    assert(pal_vga_guest_vm_write(&g->storage.guest,0xb8002UL,'Q')==PAL_VGA_GUEST_OK);
    normal=g->update_ticket;
    assert(pal_win31_vdd_update_timeout(s,ref,normal));
    assert(g->display_ticket==normal && !g->update_timer && delivered_frame.cells[2]=='Q');
    vap_current=100;
    pal_display_event_native(100,normal); pal_display_done_native(normal,0);
    assert(g->update_timer==24);
    vap_current=101;
    normal=g->update_ticket;
    assert(pal_win31_vdd_update_timeout(s,ref,normal) && g->display_ticket==normal);
    vap_current=100;
    pal_display_event_native(100,normal); pal_display_done_native(normal,1);
    assert(g->update_timer==24 && update_frames==old_frames+3);
    vap_current=101;
    g->storage.store.read=fail_font_read;
    assert(!pal_win31_vdd_update_timeout(s,ref,g->update_ticket) && g->update_timer==24);
    g->storage.store.read=reader;
    update_arm_ok=0;
    assert(!pal_win31_vdd_update_timeout(s,ref,g->update_ticket) && !g->update_timer);
    update_arm_ok=1;
    assert(pal_win31_vdd_update_poll(s,ref,1) && g->update_timer==24);
    normal=g->update_ticket;
    vap_current=100;
    assert(selected_entry(PAL_VM_SUSPEND,101)==PAL_VDD_CONTROL_OK);
    assert(!g->update_timer && !g->acknowledged);
    assert(pal_win31_vdd_update_timeout(s,ref,normal) && !g->update_timer);
    assert(selected_entry(PAL_VM_RESUME,101)==PAL_VDD_CONTROL_OK);
    assert(g->update_timer==24 && g->update_ticket!=normal);
    normal=g->update_ticket;
    vap_current=101;
    f.eax=0;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_SET_VM_TYPE,&f));
    assert(!g->update_timer && !g->acknowledged && pal_win31_vdd_update_timeout(s,ref,normal));
    assert(!g->update_timer && update_cancels==old_cancels+4);
    s->config.ordinary_ms=0;
    use_shell=0;
    update_cancels=old_cancels;
    vap_current=100;
    puts("PASS: ordinary window polling finds a text write without input and resumes after early checks");
}

/* These five functions replace only the VMM assembly endpoints. Use
 * the resident timer and BIOS callbacks, board state and shell transport. */
static unsigned vm_irq_depth,vm_canceled;
int PAL_LIFE_CALL pal_poll_install(void) { return 1; }
unsigned long PAL_LIFE_CALL pal_poll_lock(void) { return vm_irq_depth++; }
void PAL_LIFE_CALL pal_poll_unlock(unsigned long flags)
{
    assert(vm_irq_depth && --vm_irq_depth==flags);
}
unsigned long PAL_LIFE_CALL pal_timer_arm(unsigned long vm,unsigned long ticket,unsigned ms)
{
    assert(vm_irq_depth && vm==101 && ticket && (ms==5 || ms==40));
    return ms==5?23:24;
}
void PAL_LIFE_CALL pal_timer_cancel(unsigned long timer)
{
    assert(vm_irq_depth && (timer==23 || timer==24));
    ++vm_canceled;
}
static int (*native_backing_read)(void *,rg_offset,rg_u8 *,unsigned);
static int nested_input_read(void *cookie,rg_offset offset,rg_u8 *out,unsigned count)
{
    life_guest.storage.store.read=native_backing_read;
    assert(life_guest.checking_ticket && !vm_irq_depth);
    pal_poll_observe(101,1);
    assert(!life_guest.update_timer);
    return native_backing_read(cookie,offset,out,count);
}
static void native_update_tests(PAL_VddControlFrame f)
{
    PAL_VddSession *s=&runtime_fixture.selected.runtime.session;
    unsigned long ordinary,early;
    unsigned i;
    s->config.ordinary_ms=40;
    s->config.updates=&pal_vdd_vm_updates;
    vm_canceled=0;
    f.eax=1;
    vap_current=101;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_SET_VM_TYPE,&f));
    ordinary=life_guest.update_ticket;
    assert(life_guest.update_timer==24 && ordinary);
    assert(pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,&f));
    early=life_guest.update_ticket;
    assert(early!=ordinary && life_guest.update_timer==23 && vm_canceled==1);
    pal_timer_expired(ordinary,101); pal_timer_expired(early,102);
    for(i=0;i<4;++i) pal_poll_observe(102,1);
    assert(life_guest.update_ticket==early && life_guest.polls_left==4);
    native_backing_read=life_guest.storage.store.read;
    life_guest.storage.store.read=nested_input_read;
    for(i=0;i<4;++i) pal_poll_observe(101,1);
    assert(vm_canceled==2 && queued_post==early && !life_guest.update_ticket);
    vap_current=100;
    pal_display_event_native(100,early); pal_display_done_native(early,1);
    ordinary=life_guest.update_ticket;
    assert(life_guest.update_timer==24 && ordinary!=early && life_guest.acknowledged);
    vap_current=101;
    pal_timer_expired(early,101);
    assert(life_guest.update_ticket==ordinary);
    pal_timer_expired(ordinary,101);
    assert(life_guest.update_timer==24 && life_guest.update_ticket!=ordinary && queued_post==early);
    assert(pal_vga_guest_vm_write(&life_guest.storage.guest,0xb8002UL,'U')==PAL_VGA_GUEST_OK);
    ordinary=life_guest.update_ticket;
    pal_timer_expired(ordinary,101);
    assert(!life_guest.update_timer && queued_post==ordinary && life_guest.display_ticket==ordinary);
    f.eax=0;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_SET_VM_TYPE,&f));
    vap_current=100;
    pal_display_event_native(100,ordinary);
    assert(!life_guest.display_ticket && !life_guest.update_timer && !vm_irq_depth);
    s->config.ordinary_ms=0; s->config.updates=&update_ops;
    puts("PASS: resident timer and BIOS callbacks replace, acknowledge and rearm private guest checks");
}

static void public_tests(void)
{
    PAL_VddControlFrame f,before;
    PAL_VddPublicContext *c=&pal_vdd_public_context;
    unsigned op;
    public_deny=public_policy=public_messages=public_query=0;
    memset(&f,0,sizeof(f)); f.ebx=101; f.eax=0x13527654UL;
    f.esi=0x400000; f.ecx=8; f.edx=0x11223344; f.edi=0x55667788;
    f.ebp=0x1122; f.saved_esp=0xa1b2c3; f.eflags=0x246;
    before=f;
    vap_current=101;
    assert(!pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,&f) &&
           !memcmp(&f,&before,sizeof(f))); /* new or recycled lifetime */
    vap_current=100;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_PIF_STATE,&f) &&
           life_guest.pif==0x7654 && !memcmp(&f,&before,sizeof(f)));
    assert(pal_vdd_public_dispatch_native(PAL_VDD_HIDE_CURSOR,&f) && life_guest.hidden);
    assert(pal_vdd_public_dispatch_native(PAL_VDD_SET_VM_TYPE,&f) && life_guest.presentation==PAL_VDD_WINDOWED);
    assert(pal_vdd_public_dispatch_native(PAL_VDD_SET_HCUR_TRACK,&f) && life_guest.track &&
           !memcmp(&f,&before,sizeof(f)) && public_policy==2);
    assert(pal_vdd_public_dispatch_native(PAL_VDD_GET_VERSION,&f));
    assert(f.eax==0x13520100UL && f.esi==(unsigned long)c->config.identity);
    f=before;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_GET_MOD_TIME,&f) && f.eax==0xfedcba98UL);
    f=before;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_GET_GRAB_RTN,&f) && f.esi==0x345600UL);
    for(op=PAL_VDD_MSG_CLEAR;op<=PAL_VDD_MSG_CURSOR;++op) {
        f=before;
        assert(pal_vdd_public_dispatch_native(op,&f));
        if(op==PAL_VDD_MSG_CLEAR) assert(f.eax==80 && f.edx==25);
        else assert(!memcmp(&f,&before,sizeof(f)));
    }
    assert(public_messages==5);
    f=before; f.esi=0xffffffffUL;
    assert(!pal_vdd_public_dispatch_native(PAL_VDD_MSG_TEXT,&f) && public_messages==5);
    f=before;
    assert(!pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,&f) &&
           !memcmp(&f,&before,sizeof(f)));
    vap_current=101;
    windowed_update_tests(&f); /* leaves a timer for the mode change below */
    f.eax=0;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_SET_VM_TYPE,&f));
    assert(!life_guest.update_ticket && update_cancels==2);
    vap_current=100;
    pal_display_event_native(100,queued_post);
    pal_display_done_native(queued_post,1);
    assert(sent_post!=queued_post && !life_guest.acknowledged);
    vap_current=101;
    assert(!pal_win31_vdd_display_complete(&runtime_fixture.selected.runtime.session,
                                           life_guest.storage.entry.ref,frame_ticket,1));
    f=before;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,&f) &&
           !memcmp(&f,&before,sizeof(f)));
    public_deny=1;
    assert(!pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,&f));
    public_deny=0;
    vap_current=100;
    assert(!pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,&f));
    assert(pal_vdd_public_dispatch_native(PAL_VDD_QUERY_ACCESS,&f) && (f.eflags&1UL) && !public_query);
    f.ebx=100;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_QUERY_ACCESS,&f) && !(f.eflags&1UL) && public_query==1);
    public_deny=1;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_QUERY_ACCESS,&f) && (f.eflags&1UL) && public_query==1);
    f=before;
    assert(!pal_vdd_public_dispatch_native(PAL_VDD_PIF_STATE,&f) && !memcmp(&f,&before,sizeof(f)));
    public_deny=0;
    ordinary_update_tests(before);
    native_update_tests(before);
}
static PAL_VddSelectedConfig chosen;
static unsigned selected_calls,pm_calls,pm_mode;
static int select_config(PAL_VddSelectedConfig *out)
{
    ++selected_calls; *out=chosen; return 1;
}
static int pm_scope(void *cookie,unsigned long vm,unsigned long frame)
{
    return cookie==&runtime_fixture && vm==100UL && frame==NV_FRAME && nv_scope_ok;
}
static int pm_reply(void *cookie,const PAL_VddPmRequest *req,PAL_VddPmReply *reply)
{
    assert(cookie==&runtime_fixture && req->gpr[PAL_PM_EAX]==0x12345678UL);
    assert(req->gpr[PAL_PM_EBX]==0x11223344UL && req->ip==0x8765UL &&
           req->cs==0x1237u && req->ss==0x5677u && req->flags==0x202UL);
    ++pm_calls;
    if(pm_mode==1) return 0;
    reply->mask=(1u<<PAL_PM_EAX)|PAL_PM_CF;
    reply->gpr[PAL_PM_EAX]=0x12340100UL; reply->carry=1;
    if(pm_mode==2) reply->mask|=0x80u;
    if(pm_mode==3) nv_frame_pfn+=4096UL;
    if(pm_mode==4) nv_store(0x24,0x1234UL);
    if(pm_mode==5) {
        unsigned i;
        reply->mask=0x7fu; reply->carry=0;
        for(i=0;i<PAL_PM_GPRS;++i) reply->gpr[i]=0xabcdef00UL+i;
    }
    return 1;
}
static unsigned selected_entry(unsigned long msg,unsigned long vm)
{
    PAL_VddControlFrame f;
    unsigned rc;
    int tracked=switched_test && !(switched_active && switched_test==SW_CONTEXT);
    memset(&f,0,sizeof(f)); f.eax=msg; f.ebx=vm;
    if(tracked) assert(pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_CONTROL,msg,vm,&f));
    rc=pal_win31_vdd_selected_control(&runtime_fixture.selected,
        &pal_vdd_control_context,&pal_vdd_io_context,&pal_vdd_switch_context,
        &pal_vdd_page_route,&pal_vdd_public_context,&pal_vdd_pm_context,select_config,&f);
    if(tracked) assert(pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_CONTROL));
    return rc;
}
static void pm_write(unsigned long a,unsigned long v)
{
    assert(a==NV_FRAME+0x1cUL || a==NV_FRAME+0x10UL ||
           a==NV_FRAME+0x18UL || a==NV_FRAME+0x14UL ||
           a==NV_FRAME+0x04UL || a==NV_FRAME ||
           a==NV_FRAME+0x2cUL);
    ++nv_stores;
    if(!nv_bad_store) nv_store((unsigned)(a-NV_FRAME),v);
    run_hook(&nv_store_hook);
}
static void life_write(unsigned long a,unsigned long value)
{
    unsigned i;
    if(a<LIFE_HIGH || a>=LIFE_HIGH+4096UL) {
        pm_write(a,value);
        return;
    }
    a-=LIFE_HIGH;
    assert(!(a&3UL) && ((a>=0x448 && a<=0x464) || a==0x484 || a==0x488));
    ++life_stores;
    for(i=0;i<4;++i) life_page[a+i]=(rg_u8)(value>>(8u*i));
    if(life_bad_bios==2 && a==0x484) life_page[a]^=1u;
}
static const PAL_Win31V86Io pm_io={nv_current,nv_locate,life_pte,life_read,life_write};
static void pm_frame(PAL_Win31VddRuntime *r)
{
    RG_V86Frame f;
    nv_init(r->system.entry.ref,&f);
    nv_store(0x1c,0x12345678UL); nv_store(0x10,0x11223344UL);
    nv_store(0x24,0x8765UL); nv_store(0x28,0x1237UL);
    nv_store(0x34,0x5677UL); nv_store(0x2c,0x202UL);
}
static void pm_mutate_frame(void) { nv_frame_pfn+=4096UL; }
static void pm_tests(PAL_Win31VddRuntime *r)
{
    PAL_VddPmContext trial;
    rg_u8 saved[sizeof(nv_frame)];
    unsigned i;
    pm_mode=pm_calls=0;
    pm_frame(r); memcpy(saved,nv_frame,sizeof(saved));
    assert(pal_vdd_pm_dispatch_native(100,NV_FRAME) && pm_calls==1 && nv_stores==2);
    saved[0x1c]=0; saved[0x1d]=1; saved[0x2c]=3;
    assert(!memcmp(saved,nv_frame,sizeof(saved)));
    for(i=0;i<10u;++i) {
        trial=pal_vdd_pm_context;
        pm_mode=i<4u?i+1u:0;
        pm_frame(r);
        if(i==4u) nv_store(0x2c,0x20202UL); /* V86 mode refused */
        if(i==5u) nv_scope_ok=0;
        if(i==6u) nv_bad_store=1;
        if(i==7u) nv_store_hook=pm_mutate_frame;
        if(i==8u) vap_current=101;
        memcpy(saved,nv_frame,sizeof(saved));
        pm_calls=0;
        assert(!pal_win31_vdd_pm_dispatch(&trial,100,i==9u?NV_FRAME+4:NV_FRAME) &&
               trial.failed && !trial.busy);
        if(i!=6u && i!=7u) assert(!nv_stores);
        if(i>=4u && i!=6u && i!=7u) assert(!pm_calls);
        if(i!=3u && i!=7u) assert(!memcmp(saved,nv_frame,sizeof(saved)));
        assert(!pal_win31_vdd_pm_dispatch(&trial,100,NV_FRAME));
        vap_current=100;
    }
    pm_mode=5; pm_frame(r);
    memcpy(saved,nv_frame,sizeof(saved));
    assert(pal_vdd_pm_dispatch_native(100,NV_FRAME) && nv_stores==6);
    for(i=0;i<PAL_PM_GPRS;++i) {
        static const unsigned pm_off[]={0x1c,0x10,0x18,0x14,0x04,0x00};
        assert(nv_get(pm_off[i])==0xabcdef00UL+i);
        memcpy(saved+pm_off[i],nv_frame+pm_off[i],4);
    }
    assert(!memcmp(saved,nv_frame,sizeof(saved)));
    pm_mode=0;
    puts("PASS: PM callback actual current frame, exact GPR/CF-only reply, V86/foreign frame refusal, pre/post-publication PTE and mutation faults terminal");
}
static unsigned instance_calls,instance_fail;
unsigned PAL_LIFE_CALL pal_vdd_add_instance(PAL_BiosInstance *item)
{
    static const unsigned addr[]={0x449,0x484,0x4a8,0x410};
    static const unsigned size[]={30,7,4,2};
    unsigned i=instance_calls++;
    assert(i<4 && item==&runtime_fixture.selected.runtime.session.bios_items[i]);
    assert(!item->next && !item->previous && item->type==0x200);
    assert(item->linear==addr[i] && item->bytes==size[i]);
    if(instance_calls==instance_fail) return 0;
    item->next=0xffffffffu; /* VMM may mutate the list immediately */
    return 0xffffffffu;
}

/* v0337 rows 01..10 and 11..20 have the same order. Rows 21..26
 * repeat the opening six events. DOS_report is a probe query, not a
 * control notification. Finish the third guest after checking that
 * point so the fixture also verifies release of every allocation. */
static void replay_337(PAL_Win31VddRuntime *r,int et)
{
    static const unsigned events[]={
        PAL_VM_CREATE,PAL_VM_RESUME,PAL_VM_CRITICAL_INIT,PAL_VM_INIT,
        PAL_VM_SUSPEND,PAL_VM_RESUME,PAL_VM_TERMINATE,PAL_VM_SUSPEND,
        PAL_VM_NOT_EXECUTABLE,PAL_VM_DESTROY
    };
    RG_VideoVmRef prior,ref;
    unsigned run,i;
    prior.handle=prior.generation=0;
    ref=prior;
    life_stores=0;
    for(run=0;run<3;++run) {
        route_single=0;
        route_pte[1][0]=0xa0007UL;
        memset(life_page,0xa5,sizeof(life_page));
        memcpy(life_page+0x449,life_seed.bios.low,sizeof(life_seed.bios.low));
        memcpy(life_page+0x484,life_seed.bios.high,sizeof(life_seed.bios.high));
        for(i=0;i<sizeof(events)/sizeof(events[0]);++i) {
            unsigned msg=events[i];
            unsigned target=msg==PAL_VM_CRITICAL_INIT || msg==PAL_VM_INIT ||
                            msg==PAL_VM_TERMINATE;
            vap_current=nv_vm=target?101UL:100UL;
            switched_active=target;
            assert(selected_entry(msg,101)==PAL_VDD_CONTROL_OK);
            switched_active=0;
            assert(!r->failed && !life_stores &&
                   rg_video_map_physical(&r->map,r->system.entry.ref));
            if(msg==PAL_VM_CREATE) {
                ref=life_guest.storage.entry.ref;
                assert(ref.handle==101 && ref.generation>prior.generation);
                assert(!route_pte[1][0] && life_allocs==run+2);
            }
            if(prior.handle) assert(!rg_video_vm_resolve(&r->registry,prior));
            if(i<2) {
                assert(life_guest.storage.entry.state==RG_VM_CREATING &&
                       !life_guest.critical && !life_guest.initialized &&
                       !life_guest.terminating && !life_guest.binding.guest &&
                       !life_guest.storage.image.valid && !life_guest.update_timer &&
                       !life_guest.update_ticket && !life_guest.display_ticket &&
                       !pal_win31_vdd_session_lookup(&r->session,ref) &&
                       !rg_video_map_guest(&r->map,ref));
            } else if(msg==PAL_VM_DESTROY) {
                assert(!rg_video_vm_resolve(&r->registry,ref) &&
                       !life_guest.storage.phase && life_frees==run+1);
            } else if(msg==PAL_VM_NOT_EXECUTABLE) {
                assert(life_guest.storage.entry.state==RG_VM_STOPPED &&
                       !rg_video_map_guest(&r->map,ref));
            } else {
                assert(life_guest.critical && life_guest.initialized==(i>=3) &&
                       life_guest.terminating==(i>=6));
                if(msg==PAL_VM_SUSPEND) {
                    assert(life_guest.storage.entry.state==RG_VM_SUSPENDED &&
                           !rg_video_map_guest(&r->map,ref) && !life_guest.update_timer);
                } else {
                    assert(life_guest.storage.entry.state==RG_VM_RUNNABLE &&
                           pal_win31_vdd_session_lookup(&r->session,ref));
                }
            }
        }
        prior=ref;
        route_single=1;
        assert(pal_win31_vdd_roster_matches(&r->fence,100));
    }
    puts(et?"PASS: v0337 ET4000AX lifecycle, early resume and two handle reuses":
            "PASS: v0337 VGA lifecycle, early resume and two handle reuses");
}

static void session_tests(unsigned pages,int et,int no_seed)
{
    RuntimeFixture *t=&runtime_fixture;
    PAL_Win31VddRuntime *r=&t->selected.runtime;
    PAL_Win31VddRuntimeConfig cfg;
    PAL_VddSessionConfig sc;
    PAL_VddSystemBoard guest_board;
    PAL_VddPublicConfig pc;
    BootModel b;
    RG_VideoVmRef old,ref;
    unsigned long prior_ticket=0;
    PAL_VddControlFrame hint;
    unsigned long acc;
    rg_u8 value,physical;
    unsigned i;
    memset(&b,0,sizeof(b)); memset(t,0,sizeof(*t));
    memset(&base,0,sizeof(base));
    memset(&life_guest,0,sizeof(life_guest)); memset(&life_seed,0,sizeof(life_seed));
    memset(&life_guest_extra,0,sizeof(life_guest_extra)); memset(&life_seed_extra,0,sizeof(life_seed_extra));
    instance_calls=0;
    text_fixture(&b,pages,et); life_bios=b.bios;
    t->pages=pages; t->et=et; base.capacity=PAL_VGA_MEMORY_BYTES;
    life_allocs=life_frees=life_bad_bios=life_free_failures=0; life_no_seed=no_seed;
    entry_reset(et); memset(&pal_vdd_control_context,0,sizeof(pal_vdd_control_context));
    memset(&pal_vdd_io_context,0,sizeof(pal_vdd_io_context));
    memset(&pal_vdd_switch_context,0,sizeof(pal_vdd_switch_context));
    owner_route_reset(); route_single=1; bus_model=1;
    bus_linear=0x500000UL; bus_b800_linear=0x600000UL; bus_maps=bus_b800_maps=0;
    memset(&cfg,0,sizeof(cfg)); cfg.ports=&entry_ports; cfg.attest=runtime_attest;
    cfg.cookie=t; cfg.board=runtime_board; cfg.system_extra=et?&t->extra:0;
    cfg.allocation.cookie=t; cfg.allocation.allocate=life_alloc;
    cfg.allocation.release=life_release; cfg.buffer=transfer_buf;
    cfg.size=sizeof(transfer_buf); cfg.initial_scratch=17;
    cfg.fence_scope=runtime_fence_scope; cfg.boot_authorize=runtime_boot_authorize;
    cfg.routes=runtime_routes; cfg.switch_scope=runtime_switch_scope;
    cfg.io_scope=life_current_scope; cfg.lookup=runtime_lookup;
    cfg.client=&pm_io; cfg.retire_scope=runtime_retire_scope; cfg.lifecycle=runtime_lifecycle;
    memset(&sc,0,sizeof(sc)); sc.records=&life_guest; sc.count=1; sc.seed=&life_seed;
    memset(&guest_board,0,sizeof(guest_board));
    assert(et?pal_vdd_system_board_et4k(&guest_board):pal_vdd_system_board_vga(&guest_board));
    sc.cookie=t; sc.seed_extra=et?&life_seed_extra:0; sc.seed_copy=guest_board.seed_copy;
    life_guest.text=&text_pair;
    life_guest.extra=et?&life_guest_extra:0;
    sc.scope=life_scope; sc.startup_bios=life_start_bios; sc.vm_high=life_high;
    if(switched_test) {
        cfg.fence_scope=instance_scope;
        if(switched_test==SW_MATCH || switched_test==SW_MISMATCH) sc.verify_instances=1;
        else sc.instance_owned=life_owned;
        nv_vm=100;
    }
    sc.guest_prepare=guest_board.guest_prepare; sc.refresh=pal_win31_vdd_guest_refresh;
    sc.updates=&update_ops;
    cfg.session=&sc;
    memset(&pc,0,sizeof(pc)); memset(&pal_vdd_public_context,0,sizeof(pal_vdd_public_context));
    pc.cookie=t; pc.version=0x0100; memcpy(pc.identity,"PALTEST ",8);
    pc.scope=public_scope; pc.vm_policy=public_vm_policy; pc.mod_time=public_time;
    pc.grab=public_grab; pc.message=public_message; pc.query_access=public_access;
    memset(&pal_vdd_pm_context,0,sizeof(pal_vdd_pm_context));
    memset(&chosen,0,sizeof(chosen));
    chosen.runtime=cfg; chosen.public_services=pc;
    chosen.pm.cookie=t; chosen.pm.scope=pm_scope; chosen.pm.request=pm_reply;
    selected_calls=0;
    /* Reject unexpected init and incomplete selected config without
     * committing hardware resources; never retry the rejected lifetime. */
    assert(selected_entry(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_FATAL && !selected_calls);
    chosen.pm.request=0;
    assert(selected_entry(PAL_VM_SYS_CRITICAL_INIT,0)==PAL_VDD_CONTROL_VETO &&
           selected_calls==1 && !entry_assigned && !entry_pages && !life_allocs);
    chosen.pm.request=pm_reply;
    assert(selected_entry(PAL_VM_SYS_CRITICAL_INIT,0)==PAL_VDD_CONTROL_VETO && selected_calls==1);
    memset(&t->selected,0,sizeof(t->selected));
    memset(&pal_vdd_control_context,0,sizeof(pal_vdd_control_context));
    memset(&pal_vdd_public_context,0,sizeof(pal_vdd_public_context));
    selected_calls=0;
    assert(selected_entry(PAL_VM_SYS_CRITICAL_INIT,0)==PAL_VDD_CONTROL_OK &&
           selected_calls==1 && t->selected.bound);
    assert(!instance_calls);
    assert(selected_entry(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_OK);
    assert(instance_calls==(instance_fail?instance_fail:4u));
    assert(r->session.registered_items==(instance_fail?instance_fail-1:4u));
    pal_win31_vdd_session_register_bios(&r->session);
    assert(instance_calls==(instance_fail?instance_fail:4u));
    assert(r->session.bios_items[0].next==0xffffffffu);
    assert(selected_entry(PAL_VM_INIT_COMPLETE,100)==PAL_VDD_CONTROL_OK);
    assert(selected_entry(PAL_VM_SYS_VM_INIT,100)==PAL_VDD_CONTROL_OK);
    assert(selected_calls==1);
    if(switched_test==SW_BOOT) {
        route_single=0;
        assert(!r->session.startup_high && life_seed.valid);
        assert(selected_entry(PAL_VM_CREATE,101)==PAL_VDD_CONTROL_VETO);
        assert(life_allocs==1 && !life_guest.storage.phase);
        assert(selected_entry(PAL_VM_NOT_EXECUTABLE,101)==PAL_VDD_CONTROL_OK);
        assert(selected_entry(PAL_VM_DESTROY,101)==PAL_VDD_CONTROL_OK);
        assert(!r->failed && !life_frees);
        route_mode=bus_model=0; fence_reset();
        return;
    }
    if(instance_fail) {
        unsigned before=life_allocs;
        assert(life_seed.valid);
        route_single=0;
        assert(selected_entry(PAL_VM_CREATE,101)==PAL_VDD_CONTROL_VETO);
        assert(life_allocs==before && !life_guest.storage.phase);
        puts("PASS: partial BIOS registration blocks guests without retry");
        return;
    }
    if(!switched_test) {
        puts("PASS: four resident BIOS ranges registered once at Device_Init");
        pm_tests(r);
        puts("PASS: selected initial DDB binds all resident routes once before reservation; incomplete platform terminally vetoed");
    }
    if(no_seed) {
        assert(r->session.seed_unavailable && !life_seed.valid &&
               rg_video_map_physical(&r->map,r->system.entry.ref));
        route_single=0;
        assert(selected_entry(PAL_VM_CREATE,101)==PAL_VDD_CONTROL_VETO &&
               life_allocs==1 && rg_video_map_ready(&r->map) && !life_guest.storage.phase);
        assert(selected_entry(PAL_VM_NOT_EXECUTABLE,101)==PAL_VDD_CONTROL_OK);
        assert(selected_entry(PAL_VM_DESTROY,101)==PAL_VDD_CONTROL_OK);
        route_mode=bus_model=0; fence_reset();
        puts("PASS: explicit unavailable firmware text seed permits system-only bootstrap and vetoes DOS creation without allocation or grant");
        return;
    }
    assert(life_seed.valid);
    if(switched_test==SW_MATCH) {
        /* A missing create target and a foreign replacement both fail
         * before allocating any guest pages or changing aperture state. */
        unsigned closes=fence_closes;
        assert(route_single && life_allocs==1);
        assert(selected_entry(PAL_VM_CREATE,101)==PAL_VDD_CONTROL_VETO);
        route_single=0; fence_list=2;
        assert(selected_entry(PAL_VM_CREATE,101)==PAL_VDD_CONTROL_VETO);
        fence_list=0;
        assert(!life_guest.storage.phase && life_allocs==1 && fence_closes==closes);
        replay_337(r,et);
        route_mode=bus_model=0; fence_reset();
        return;
    }
    physical=m.plane[0][0]; old.handle=old.generation=0;
    for(i=0;i<3u;++i) {
        route_single=0; route_pte[1][0]=0xa0007UL;
        assert(selected_entry(PAL_VM_CREATE,101)==PAL_VDD_CONTROL_OK);
        ref=life_guest.storage.entry.ref;
        assert(ref.handle==101 && ref.generation>old.generation &&
               life_guest.storage.entry.state==RG_VM_CREATING && !route_pte[1][0]);
        assert(!pal_win31_vdd_session_lookup(&r->session,ref));
        memset(life_page,0xa5,sizeof(life_page));
        life_stores=0;
        if(switched_test) {
            unsigned long saved_vm=nv_vm;
            unsigned result;
            unsigned long old_current=vap_current;
            if(switched_test==SW_ONE ||
               switched_test==SW_MISMATCH) {
                memcpy(life_page+0x449,life_seed.bios.low,sizeof(life_seed.bios.low));
                memcpy(life_page+0x484,life_seed.bios.high,sizeof(life_seed.bios.high));
                life_page[0x48a]^=1;
                if(switched_test==SW_MISMATCH)
                    assert(selected_entry(PAL_VM_RESUME,101)==PAL_VDD_CONTROL_OK);
            }
            switched_active=1;
            vap_current=101;
            nv_vm=switched_test==SW_WRONG?100:101;
            if(switched_test==SW_ROSTER) fence_list=2;
            if(switched_test==SW_REENTRY) fence_reentry=1;
            result=selected_entry(PAL_VM_CRITICAL_INIT,101);
            switched_active=0;
            vap_current=old_current;
            nv_vm=saved_vm;
            if(switched_test==SW_OK || switched_test==SW_ONE) {
                unsigned expected=0,k;
                if(switched_test==SW_OK) {
                    for(k=0;k<sizeof(life_seed.bios.low);++k) expected+=life_seed.bios.low[k]!=0xa5;
                    for(k=0;k<sizeof(life_seed.bios.high);++k) expected+=life_seed.bios.high[k]!=0xa5;
                } else if(switched_test==SW_ONE) expected=1;
                assert(result==PAL_VDD_CONTROL_OK && life_guest.critical);
                memset(life_expected,0xa5,sizeof(life_expected));
                memcpy(life_expected+0x449,life_seed.bios.low,sizeof(life_seed.bios.low));
                memcpy(life_expected+0x484,life_seed.bios.high,sizeof(life_seed.bios.high));
                assert(life_stores==expected && !memcmp(life_page,life_expected,sizeof(life_page)));
            } else {
                assert(result==PAL_VDD_CONTROL_VETO && !life_guest.critical);
                assert(!life_guest.storage.slot.saved && !life_guest.storage.image.valid);
                assert(life_stores==(switched_test>=SW_CHANGE && switched_test<=SW_CORRUPT?1u:0u));
            }
            if(switched_test==SW_MISMATCH) {
                assert(selected_entry(PAL_VM_NOT_EXECUTABLE,101)==PAL_VDD_CONTROL_OK);
                assert(selected_entry(PAL_VM_DESTROY,101)==PAL_VDD_CONTROL_OK);
                assert(!pal_win31_vdd_session_lookup(&r->session,ref) &&
                       !life_guest.storage.phase && !r->failed && life_frees==1);
                route_single=1;
                assert(pal_win31_vdd_roster_matches(&r->fence,100));
                route_single=0;
                assert(selected_entry(PAL_VM_CREATE,101)==PAL_VDD_CONTROL_OK);
                assert(life_guest.storage.entry.ref.generation>ref.generation &&
                       !rg_video_vm_resolve(&r->registry,ref));
                assert(selected_entry(PAL_VM_NOT_EXECUTABLE,101)==PAL_VDD_CONTROL_OK);
                assert(selected_entry(PAL_VM_DESTROY,101)==PAL_VDD_CONTROL_OK);
                assert(life_frees==2 && !life_guest.storage.phase && !life_stores);
            }
            route_mode=bus_model=0; fence_reset();
            return;
        }
        life_bad_bios=i==0?(et?2u:1u):0u;
        if(life_bad_bios) {
            assert(selected_entry(PAL_VM_CRITICAL_INIT,101)==PAL_VDD_CONTROL_VETO);
            assert(!life_guest.storage.slot.saved && !life_guest.storage.image.valid);
            assert(life_stores==(et?9u:0u) && !life_guest.critical);
        } else {
            assert(selected_entry(PAL_VM_CRITICAL_INIT,101)==PAL_VDD_CONTROL_OK);
            memset(life_expected,0xa5,sizeof(life_expected));
            memcpy(life_expected+0x449,life_seed.bios.low,sizeof(life_seed.bios.low));
            memcpy(life_expected+0x484,life_seed.bios.high,sizeof(life_seed.bios.high));
            assert(life_stores==10 && !memcmp(life_page,life_expected,sizeof(life_page)));
            assert(life_guest.storage.guest.timing_serial==life_guest.storage.slot.snapshot_serial);
            assert(life_guest.storage.guest.board==(et?(const void *)&extended:0));
            assert(!guest_board.guest_prepare(t,&life_guest.storage));
            assert(selected_entry(PAL_VM_INIT,101)==PAL_VDD_CONTROL_OK);
            assert(selected_entry(PAL_VM_RESUME,101)==PAL_VDD_CONTROL_OK);
            assert(rg_video_map_guest(&r->map,ref) && rg_video_map_physical(&r->map,r->system.entry.ref));
            assert(pal_win31_vdd_session_lookup(&r->session,ref)==&life_guest.binding);
            if(old.handle) assert(!pal_win31_vdd_session_lookup(&r->session,old));
            assert(pal_vga_guest_vm_read(&life_guest.storage.guest,0xb8000UL,&value)==PAL_VGA_GUEST_OK && value==32);
            assert(pal_vga_guest_vm_write(&life_guest.storage.guest,0xb8000UL,'Z')==PAL_VGA_GUEST_OK);
            assert(m.plane[0][0]==physical);
            assert(!life_guest.pif && !life_guest.hidden && life_guest.presentation==PAL_VDD_PRESENTATION_UNKNOWN && !life_guest.track);
            public_tests();
            vap_current=101;
            acc=0xfedcba00UL;
            assert(pal_vdd_io_dispatch_native(&acc,101,PAL_WIN31_IO_BYTE_IN,0x3cc) &&
                   acc==(0xfedcba00UL|life_guest.storage.image.regs.misc));
            vap_current=100;
            acc=0;
            assert(pal_win31_vdd_io_complete(&pal_vdd_io_context,&acc,100,PAL_WIN31_IO_BYTE_IN,0x3cc));
            memset(&hint,0,sizeof(hint)); hint.ebx=101; hint.eax=1;
            vap_current=101;
            assert(pal_vdd_public_dispatch_native(PAL_VDD_SET_VM_TYPE,&hint));
            assert(pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,&hint));
            if(prior_ticket) {
                assert(pal_win31_vdd_update_timeout(&r->session,old,prior_ticket));
                assert(life_guest.update_ticket && life_guest.polls_left==4);
            }
            prior_ticket=life_guest.update_ticket;
            vap_current=100;
            assert(selected_entry(PAL_VM_SUSPEND,101)==PAL_VDD_CONTROL_OK &&
                   !rg_video_map_guest(&r->map,ref));
            assert(selected_entry(PAL_VM_RESUME,101)==PAL_VDD_CONTROL_OK &&
                   rg_video_map_guest(&r->map,ref));
            assert(!life_guest.update_ticket && update_cancels==3);
            vap_current=101;
            assert(pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,&hint));
            assert(pal_win31_vdd_update_timeout(&r->session,ref,prior_ticket));
            assert(life_guest.update_ticket && life_guest.polls_left==4);
            prior_ticket=life_guest.update_ticket;
            if(i==2) {
                pal_win31_vdd_session_close_updates(&r->session);
                assert(!life_guest.update_ticket && update_cancels==4);
                assert(pal_win31_vdd_update_timeout(&r->session,ref,prior_ticket));
                assert(!pal_vdd_public_dispatch_native(PAL_VDD_CHECK_UPDATE_SOON,&hint));
            }
            vap_current=100;
            assert(selected_entry(PAL_VM_TERMINATE,101)==PAL_VDD_CONTROL_OK &&
                   rg_video_map_guest(&r->map,ref)); /* still executing cleanup */
            assert(!life_guest.update_ticket && update_cancels==4);
        }
        assert(selected_entry(PAL_VM_NOT_EXECUTABLE,101)==PAL_VDD_CONTROL_OK);
        assert(!rg_video_map_guest(&r->map,ref));
        /* Fail the free after a live DOS session, then fail its first
         * retry. A later Create_VM must recover the only guest slot. */
        if(i==1) life_free_failures=2;
        assert(selected_entry(PAL_VM_DESTROY,101)==PAL_VDD_CONTROL_OK);
        assert(!rg_video_vm_find(&r->registry,101) &&
               !pal_win31_vdd_session_lookup(&r->session,ref));
        if(i==1) {
            assert(life_guest.storage.phase==PAL_VGA_VM_STORAGE_PENDING &&
                   life_guest.pages.handle==0x2000UL && life_free_failures==1);
            assert(selected_entry(PAL_VM_CREATE,101)==PAL_VDD_CONTROL_VETO);
            assert(!life_free_failures && life_frees==1 && life_allocs==3 &&
                   life_guest.pages.handle==0x2000UL && life_guest.pages.linear==life_memory &&
                   life_guest.storage.phase==PAL_VGA_VM_STORAGE_PENDING &&
                   !rg_video_vm_find(&r->registry,101) &&
                   rg_video_map_physical(&r->map,r->system.entry.ref));
            assert(selected_entry(PAL_VM_NOT_EXECUTABLE,101)==PAL_VDD_CONTROL_OK);
            assert(selected_entry(PAL_VM_DESTROY,101)==PAL_VDD_CONTROL_OK);
        } else {
            assert(life_frees==i+1 && life_guest.storage.phase==PAL_VGA_VM_STORAGE_EMPTY &&
                   !life_guest.pages.handle && !life_guest.pages.lease);
        }
        route_single=1;
        old=ref;
    }
    assert(life_allocs==4 && rg_video_map_physical(&r->map,r->system.entry.ref) &&
           r->system.image.valid && m.plane[0][0]==physical && !t->lifecycle_calls);
    route_mode=bus_model=0; fence_reset();
    puts(et?"PASS: ET4000AX guest BIOS video data verified, corrupt readback vetoed":
            "PASS: VGA guest BIOS video data verified, shared page vetoed");
    puts(et?"PASS: ET4000AX resident private guest binding and timing":
            "PASS: VGA resident private guest binding and timing");
    puts("PASS: detached DOS video pages survive failed free and retry, then the guest slot reopens");
    puts("PASS: dirty frame queued, shell refusal retried, matched completion and stale event discarded");
    puts("PASS: private text frame, clean comparison, cell and cursor changes, matched display completion");
    puts("PASS: windowed DOS update timer and fourth poll, coalescing, cancellation, stale delivery and recycled VM handle");
    puts("PASS: native control session text seed, per-VM allocation, mapping closure, private dispatch, suspend/resume, termination, destruction and recycled handle isolation");
    puts("PASS: ring-0 service return envelope, exact PIF/type/hide/track, real provider gates, message dimensions, query refusal and qualified update hints");
}

/* Actual system-only platform configuration and both real selected
 * board factories. Only machine/VMM services are mocked. */
static PAL_VddPrivatePlatform private_platform;
static int private_case;
static rg_u8 b8_ram[4096];
static unsigned b8_maps,b8_closed,b8_free,b8_detached,b8_fail;
static unsigned long b8_frame(rg_u8 *p) { assert(p==b8_ram); return 0x640000UL; }
static unsigned long b8_nul(void) { return 0x9000UL; }
static unsigned long b8_map(unsigned long h,unsigned long vm)
{
    assert(vm==101 && !b8_free && !(route_pte[1][24]&7UL));
    if(h==b8_nul()) {
        assert(private_platform.guest.storage.entry.state==RG_VM_STOPPED);
        ++b8_detached;
        assert(pal_win31_vdd_ingress_current()->a==PAL_VM_NOT_EXECUTABLE);
        route_pte[1][24]=b8_fail==3?0x640007UL:0x81007UL;
    } else {
        assert(h==0x6000UL && vap_current==101 && !b8_detached);
        ++b8_maps;
        route_pte[1][24]=b8_fail==1?0x641007UL:0x640067UL;
    }
    return 1;
}
static unsigned long b8_close(unsigned long vm)
{
    assert(vm==101 && (route_pte[1][24]&7UL));
    ++b8_closed;
    if(b8_fail!=2) route_pte[1][24]&=~7UL;
    return 1;
}
static PAL_VddSystemPlatform sys_platform;
static unsigned long private_alloc(void *cookie,unsigned long count,rg_u8 **ptr)
{
    RuntimeFixture *t=cookie;
    if(!t->allocs) return runtime_alloc(cookie,count,ptr);
    if(count==1) { *ptr=b8_ram; return 0x6000UL; }
    assert(count*4096UL==t->pages*PAL_VGA_MEMORY_BYTES);
    ++life_allocs; *ptr=life_memory;
    memset(*ptr,0,count*4096UL);
    return 0x2000UL;
}
static int private_free(void *cookie,unsigned long h)
{
    if(h==0x6000UL) {
        assert(pal_win31_vdd_ingress_current()->a==PAL_VM_DESTROY);
        assert(b8_detached==1 && !(route_pte[1][24]&7UL));
        ++b8_free; return 1;
    }
    return h==0x2000UL?life_release(cookie,h):runtime_free(cookie,h);
}
static PAL_VddSystemBoard sys_board;
static PAL_Win31PageServices sys_pages;
static rg_u8 sys_bda[4096],sys_bda_expected[4096];
static unsigned sys_bda_bad,sys_bda_stores;
static int sys_pte(unsigned long a,unsigned long *v)
{
    if(private_case && a==LIFE_HIGH+0xb8000UL) { *v=route_pte[1][24]; return 1; }
    if(private_case && switched_active) {
        if(a>=LIFE_HIGH+4096UL && a<LIFE_HIGH+0x100000UL)
            a=NV_HIGH+(a-LIFE_HIGH);
        return life_pte(a,v);
    }
    if(a<4096UL || (a>=NV_HIGH && a<NV_HIGH+4096UL)) {
        *v=(a>=NV_HIGH && sys_bda_bad==1?0x11000UL:0x10000UL)|7UL;
        return 1;
    }
    return nv_pte(a,v);
}
static rg_u8 sys_read(unsigned long a)
{
    if(private_case && switched_active) {
        if(a>=LIFE_HIGH+4096UL && a<LIFE_HIGH+0x100000UL)
            a=NV_HIGH+(a-LIFE_HIGH);
        return life_read(a);
    }
    if(a<4096UL) return sys_bda[a];
    if(a>=NV_HIGH && a<NV_HIGH+4096UL) {
        a-=NV_HIGH;
        return (rg_u8)(sys_bda[a]^((sys_bda_bad==2 && a==0x449UL)?1u:0u));
    }
    return nv_read(a);
}
static void sys_write(unsigned long a,unsigned long v)
{
    unsigned i;
    if(a>=NV_HIGH && a<NV_HIGH+4096UL) {
        a-=NV_HIGH;
        assert((a>=0x448UL && a<=0x464UL) || (a>=0x484UL && a<=0x488UL));
        ++sys_bda_stores;
        for(i=0;i<4u;++i) sys_bda[a+i]=(rg_u8)(v>>(8u*i));
        return;
    }
    if(private_case && switched_active) nv_write(a,v);
    else pm_write(a,v);
}
static unsigned long sys_locate(unsigned long vm,unsigned long *high)
{
    unsigned long frame=nv_locate(vm,high);
    if(private_case && switched_active) *high=LIFE_HIGH;
    return frame;
}
static const PAL_Win31V86Io sys_io={nv_current,sys_locate,sys_pte,sys_read,sys_write};
static unsigned long private_now;
static unsigned private_ticks;
static unsigned long private_clock(void) { ++private_ticks; return private_now; }
static void private_time(unsigned long expected)
{
    PAL_VddControlFrame f,before;
    unsigned ticks=private_ticks;
    memset(&f,0xa5,sizeof(f)); f.ebx=101; before=f;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_GET_MOD_TIME,&f));
    before.eax=expected;
    assert(!memcmp(&before,&f,sizeof(f)) && ticks==private_ticks);
}
static unsigned private_checks,private_debug,private_samples,private_change;
static unsigned long private_cb;
static int private_vm_status(unsigned long vm,unsigned long *status)
{
    assert(vm==101 && nv_vm==vm && !fence_reentry);
    ++private_samples;
    if(private_debug) return 0;
    *status=(private_change && private_change==private_samples)?0x4001UL:private_cb;
    return 1;
}
static PAL_Win31PageResult private_attempt(PAL_Win31VddRuntime *r,RG_VideoVmRef ref)
{
    return pal_win31_page_native_instruction(&r->map,r->config.lookup,
        r->config.cookie,ref,0xb8,r->config.client,r->config.retire_scope,r->config.cookie,0);
}
static int private_instruction(RG_VideoVmRef ref,unsigned long page)
{
    ++private_checks;
    return page==0xb8UL && nv_scope(0,ref);
}
static void private_text_access(RG_VideoVmRef ref)
{
    RG_V86Frame f;
    unsigned long maps=route_maps,writes=m.aperture_writes,reads=m.aperture_reads;
    PAL_Win31VddRuntime *r=private_platform.desktop.runtime;
    RG_VideoVmRef stale=ref;
    ++stale.generation;
    nv_init(ref,&f);
    nv_use_route=1;
    nv_store(nv_seg[RG_V86_DS],0xa5a5b800UL);
    nv_code.bytes[2]=2; nv_code.bytes[3]=0;
    assert(!private_platform.instruction_scope);
    private_checks=0;
    assert(pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_PAGE,101,0xb8,0));
    private_cb=0x4000UL;
    private_debug=private_change=private_samples=0;
    private_platform.undebugged_status=private_vm_status;
    /* A v0343 match alone must never retire the guest instruction. */
    assert(private_attempt(r,ref)==PAL_WIN31_PAGE_DENIED && private_samples==1);
    private_platform.instruction_scope=private_instruction;
    private_platform.undebugged_status=0;
    assert(private_attempt(r,ref)==PAL_WIN31_PAGE_DENIED);
    private_platform.undebugged_status=private_vm_status;
    private_debug=1;
    assert(private_attempt(r,ref)==PAL_WIN31_PAGE_DENIED);
    private_debug=0; fence_reentry=1;
    assert(private_attempt(r,ref)==PAL_WIN31_PAGE_DENIED);
    fence_reentry=0; private_cb=0x4001UL;
    assert(private_attempt(r,ref)==PAL_WIN31_PAGE_DENIED);
    assert(!private_checks);
    private_cb=0x4000UL;
    private_samples=0; private_change=2;
    assert(private_attempt(r,ref)==PAL_WIN31_PAGE_DENIED && private_samples==2);
    private_change=0;
    nv_store(0x2c,0x23346UL);
    assert(private_attempt(r,ref)==PAL_WIN31_PAGE_BAD_FRAME);
    nv_store(0x2c,0x33246UL);
    assert(private_attempt(r,ref)==PAL_WIN31_PAGE_BAD_FRAME);
    nv_store(0x2c,0x3246UL);
    assert(private_attempt(r,ref)==PAL_WIN31_PAGE_BAD_FRAME);
    assert(!nv_stores && private_ticks==2 && nv_get(0x24)==f.ip);
    nv_store(0x2c,0x23246UL);
    private_checks=0;
    assert(!r->config.retire_scope(r->config.cookie,stale));
    nv_scope_ok=0;
    assert(!r->config.retire_scope(r->config.cookie,ref));
    assert(private_checks==1 && !nv_stores);
    nv_scope_ok=1;
    assert(pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_PAGE));
    assert(!r->config.retire_scope(r->config.cookie,ref));
    private_checks=0;
    assert(pal_vdd_page_resolve_native(0xb8,101));
    assert(nv_stores==1 && nv_get(0x24)==f.ip+5 && private_checks>1);
    assert(private_ticks==3);
    private_now=900;
    private_time(17);
    nv_store(0x24,f.ip);
    nv_store(0x2c,0x23206UL);
    nv_code.bytes[0]=0xa0; nv_code.bytes[1]=2; nv_code.bytes[2]=0;
    nv_code.size=3;
    assert(pal_vdd_page_resolve_native(0xb8,101));
    assert(nv_stores==3 && nv_get(0x24)==f.ip+3 &&
           nv_get(0x1c)==((f.gpr[0]&~255UL)|0x57UL));
    assert(route_maps==maps && m.aperture_writes==writes && m.aperture_reads==reads);
    private_time(17);
    assert(private_ticks==3);
    private_platform.instruction_scope=0;
    private_platform.undebugged_status=0;
    nv_use_route=0;
}
static int mapped_read(void *cookie,rg_offset off,rg_u8 *out,unsigned n)
{
    /* The mapped timer must skip stale plane 0/1 and still get fonts. */
    assert(off>=private_platform.guest.storage.store.capacity/2UL);
    return native_backing_read(cookie,off,out,n);
}
static void grab_pixels(PAL_VddTextFrame *f)
{
    unsigned char line[321],colors[65];
    unsigned y;
    line[320]=colors[64]=91;
    assert(f->cells[0]==0x50 && f->cells[1]==0x1e);
    for(y=0;y<400;++y) assert(pal_grab_line(f,y,1,1,line,320));
    assert(!pal_grab_line(f,400,1,1,line,320));
    assert(!pal_grab_line(f,0,1,1,line,319));
    f->glyph[0x50][0]=0x81;
    f->cells[1]=0x9e;
    f->mode=0;
    assert(pal_grab_line(f,0,0,0,line,320) && line[0]==0xe9 && line[3]==0x9e);
    f->mode=8;
    assert(pal_grab_line(f,0,0,0,line,320) && line[0]==0x11);
    assert(pal_grab_line(f,0,1,0,line,320) && line[0]==0xe1);
    memset(f->cursor,0,4);
    assert(pal_grab_line(f,0,0,1,line,320) && line[3]==0xee);
    f->cursor[0]=32;
    assert(pal_grab_line(f,0,0,1,line,320) && line[3]==0x11);
    f->planes=7; f->mode=128; f->palette[6]=0x32;
    f->select_color=5; f->pel_mask=0xef;
    f->dac[0x42][0]=63; f->dac[0x42][1]=32; f->dac[0x42][2]=0;
    assert(!pal_grab_colors(f,colors,63));
    assert(pal_grab_colors(f,colors,64));
    assert(!colors[56] && colors[57]==130 && colors[58]==255 && !colors[59]);
    assert(line[320]==91 && colors[64]==91);
    f->hidden=1;
    assert(!pal_grab_line(f,0,1,1,line,320));
}
static int grab_pm(PAL_VddSession *s,unsigned long op,RG_VideoVmRef ref,
                   unsigned long version,unsigned long ticket,unsigned long offset)
{
    pm_frame(s->runtime);
    nv_store(0x1c,op); nv_store(0x10,ref.handle); nv_store(0x18,version);
    nv_store(0x14,ticket); nv_store(4,offset); nv_store(0,0);
    assert(pal_vdd_pm_dispatch_native(100,NV_FRAME));
    return !(nv_get(0x2c)&1);
}

static PAL_GrabReader grab_reader;
static unsigned grab_calls,grab_fault;
static int grab_exchange(void *cookie,PAL_GrabRegs *a)
{
    PAL_VddSession *s=cookie;
    RG_VideoVmRef ref;
    unsigned long op=a->ax,off=a->si;
    ++grab_calls;
    ref.handle=a->bx; ref.generation=a->cx;
    assert(!a->di);
    if(grab_fault==4 && op==PAL_PM_GRAB_MAP1) return 0;
    if(grab_fault==5 && op==PAL_PM_GRAB_MAP1) ++off;
    if(grab_fault==6 && op==PAL_PM_GRAB_READ) return 0;
    if(op==PAL_PM_GRAB_READ && off==0) {
        assert(!pal_grab_read(&grab_reader,grab_exchange,s,a->bx,a->cx,0));
        if(grab_fault==1) return 0;
        if(grab_fault==2) pal_display_done_native(a->dx,1);
    }
    /* For the v0357 full-copy fault cases, simulate a missed baseline. */
    if(grab_fault>=1 && grab_fault<=3 && op==PAL_PM_GRAB_QUERY && a->dx) a->dx^=0x80000000UL;
    if(!grab_pm(s,op,ref,a->cx,a->dx,off)) return 0;
    a->ax=nv_get(0x1c); a->bx=nv_get(0x10); a->cx=nv_get(0x18);
    a->dx=nv_get(0x14); a->si=nv_get(4); a->di=nv_get(0);
    if(grab_fault==7 && op==PAL_PM_GRAB_QUERY) ++a->cx;
    if((grab_fault==8 || grab_fault==9) && op==PAL_PM_GRAB_QUERY)
        a->si&=~PAL_GRAB_LITERAL;
    if(grab_fault==8 && op==PAL_PM_GRAB_MAP0) a->ax&=~1UL;
    if(grab_fault==9 && op==PAL_PM_GRAB_MAP1) a->di&=~(1UL<<18);
    if(grab_fault==3 && op==PAL_PM_GRAB_READ && off+24>PAL_GRAB_BYTES) a->di=1;
    return 1;
}
static int grab_transfer(PAL_VddSession *s,RG_VideoVmRef ref,unsigned repaint,unsigned fault)
{
    grab_calls=0; grab_fault=fault;
    return pal_grab_read(&grab_reader,grab_exchange,s,ref.handle,ref.generation,repaint);
}

static void mapped_delivery(PAL_VddSession *s,PAL_VddGuestRecord *g,int cursor_change)
{
    static PAL_VddTextFrame copy;
    const PAL_GrabImage *shown;
    RG_VideoVmRef ref=g->storage.entry.ref,stale=ref;
    unsigned long early=g->update_ticket,next;
    unsigned i;
    queue_guest=g; send_ok=1; sent_post=queued_post=0;
    native_backing_read=g->storage.store.read;
    g->storage.store.read=mapped_read;
    for(i=0;i<4;++i) pal_poll_observe(101,1);
    assert(early && queued_post==early && g->display_ticket==early && !g->update_timer);
    assert(!memcmp(g->text->frame[0].cells,b8_ram,4000));
    b8_ram[3999]^=0x11;
    assert(g->text->frame[0].cells[3999]!=b8_ram[3999]);
    switched_active=0; nv_vm=vap_current=100;
    assert(!pal_win31_vdd_copy_text(s,ref,early,&copy));
    assert(!grab_pm(s,PAL_PM_GRAB_QUERY,ref,0,0,0));
    pal_display_event_native(100,early);
    assert(grab_pm(s,PAL_PM_GRAB_QUERY,ref,0,0,0));
    assert(nv_get(0x1c)==PAL_PM_GRAB_REPLY && nv_get(0x18)==ref.generation &&
           nv_get(0x14)==early && nv_get(4)==sizeof(copy));
    assert(!grab_pm(s,PAL_PM_GRAB_QUERY,ref,0,0,1));
    assert(grab_pm(s,PAL_PM_GRAB_READ,ref,ref.generation,early,0));
    assert((nv_get(0x1c)&65535UL)==0x1e50UL);
    assert(!grab_pm(s,PAL_PM_GRAB_READ,ref,ref.generation,early,1));
    assert(!grab_pm(s,PAL_PM_GRAB_READ,ref,ref.generation,early,0xffffffffUL));
    ++stale.generation;
    assert(!grab_pm(s,PAL_PM_GRAB_READ,ref,stale.generation,early,0));
    assert(!pal_win31_vdd_copy_text(s,stale,early,&copy));
    assert(pal_win31_vdd_copy_text(s,ref,early,&copy));
    assert(copy.cells[3999]!=b8_ram[3999]);
    memset(&grab_reader,0,sizeof(grab_reader));
    assert(!grab_transfer(s,ref,0,0) && !grab_calls);
    grab_fault=7;
    assert(!pal_grab_connect(&grab_reader,grab_exchange,s));
    assert(!grab_transfer(s,ref,0,0) && !grab_calls);
    assert(pal_grab_connect(&grab_reader,grab_exchange,s));
    assert(!pal_grab_read(&grab_reader,grab_exchange,0,ref.handle,ref.generation,0));
    assert(!grab_transfer(s,ref,0,8) && grab_calls==3);
    assert(!grab_transfer(s,ref,0,9) && grab_calls==3);
    assert(!grab_transfer(s,stale,0,0) && grab_calls==1);
    assert(!pal_grab_current(&grab_reader));
    assert(grab_transfer(s,ref,0,0) && grab_calls<=373);
    if(!b8_fail) printf("Initial frame (%s): %u calls after negotiation\n",
                       cursor_change?"mixed":"mostly blank",grab_calls);
    if(!cursor_change) assert(grab_calls<220);
    shown=pal_grab_current(&grab_reader);
    assert(shown && shown->vm==ref.handle && shown->generation==ref.generation &&
           shown->ticket==early && !memcmp(&shown->frame,&copy,sizeof(copy)));
    grab_pixels(&copy);
    assert(!g->acknowledged && g->display_ticket==early);
    pal_display_done_native(early,1);
    assert(sent_post==early && g->acknowledged==1 && g->update_timer==24);
    switched_active=1; nv_vm=vap_current=101;
    /* Cursor address is in the final partial block of the second map. */
    if(cursor_change) g->storage.image.regs.crtc[15]^=1;
    next=g->update_ticket;
    pal_timer_expired(next,101);
    assert(next!=early && queued_post==next && g->display_ticket==next);
    assert(!memcmp(g->text->frame[1].cells,b8_ram,4000));
    switched_active=0; nv_vm=vap_current=100;
    pal_display_event_native(100,next); pal_display_done_native(early,1);
    assert(g->display_ticket==next && g->acknowledged==1);
    assert(pal_win31_vdd_copy_text(s,ref,early,&copy) && copy.cells[1]==0x1e);
    assert(copy.cells[3999]!=b8_ram[3999]);
    assert(pal_win31_vdd_copy_text(s,ref,next,&copy) && copy.cells[3999]==b8_ram[3999]);
    assert(grab_transfer(s,ref,1,0) && grab_calls==1);
    assert(!grab_transfer(s,ref,0,4) && grab_calls==3);
    assert(!grab_transfer(s,ref,0,5) && grab_calls==3);
    assert(!grab_transfer(s,ref,0,6) && grab_calls==4);
    assert(pal_grab_current(&grab_reader)==shown && shown->ticket==early);
    assert(grab_transfer(s,ref,0,0) && grab_calls==(cursor_change?6u:5u));
    assert(!memcmp(&pal_grab_current(&grab_reader)->frame,&copy,sizeof(copy)));
    assert(grab_transfer(s,ref,0,0) && grab_calls==1);
    /* Restore the previous presentation for the interrupted full transfers. */
    assert(grab_transfer(s,ref,1,0) && grab_calls<=373);
    shown=pal_grab_current(&grab_reader);
    assert(!grab_transfer(s,ref,0,1) && grab_calls==(cursor_change?2u:4u));
    assert(!grab_transfer(s,ref,0,3) && grab_calls<=372);
    /* The sent frame remains readable after completion, but it is no
     * longer pending. Only the final same-role query can detect this. */
    assert(!grab_transfer(s,ref,0,2) && grab_calls<=373);
    assert(pal_grab_current(&grab_reader)==shown && shown->ticket==early &&
           !memcmp(&shown->frame,&g->text->frame[0],sizeof(copy)));
    assert(grab_transfer(s,ref,1,0) && grab_calls<=373);
    assert(pal_grab_current(&grab_reader)!=shown);
    shown=pal_grab_current(&grab_reader);
    assert(shown->ticket==next && !memcmp(&shown->frame,&copy,sizeof(copy)));
    grab_fault=7;
    assert(!pal_grab_connect(&grab_reader,grab_exchange,s));
    assert(!pal_grab_current(&grab_reader));
    assert(!pal_win31_vdd_copy_text(s,ref,early,&copy));
    assert(pal_win31_vdd_copy_text(s,ref,next,&copy));
    assert(!grab_pm(s,PAL_PM_GRAB_READ,ref,ref.generation,early,0));
    assert(grab_pm(s,PAL_PM_GRAB_QUERY,ref,0,0,1) && nv_get(0x14)==next);
    assert(grab_pm(s,PAL_PM_GRAB_READ,ref,ref.generation,next,sizeof(copy)/24*24));
    assert(!nv_get(0) && !nv_get(4));
    switched_active=1; nv_vm=vap_current=101;
    assert(g->acknowledged==2 && g->update_timer==24);
    /* Tail-only changes persist in RAM but do not dirty visible cells. */
    b8_ram[4095]^=1;
    pal_timer_expired(g->update_ticket,101);
    assert(!g->display_ticket && queued_post==next && g->update_timer==24);
    assert(!b8_closed && b8_maps==1 && !vm_irq_depth);
    g->storage.store.read=native_backing_read;
    queue_guest=&life_guest;
}
static void private_ram_page(PAL_VddSession *s,PAL_VddGuestRecord *g)
{
    static PAL_VddTextBaseline base;
    static rg_u8 ram[4096],original[MAX_VRAM];
    static PAL_VddTextFrame frame;
    RG_VideoVmRef ref=g->storage.entry.ref,stale=ref;
    PAL_VgaLatchImage latch=g->storage.image.latches;
    rg_offset capacity=g->storage.store.capacity,plane=capacity/4UL;
    unsigned i,ticks=private_ticks;
    unsigned long maps=route_maps,writes=m.aperture_writes,reads=m.aperture_reads;
    ++stale.generation;
    memset(&base,0,sizeof(base));
    memcpy(original,life_memory,capacity);
    assert(!pal_win31_vdd_text_export(s,stale,&base,ram));
    assert(pal_win31_vdd_text_export(s,ref,&base,ram));
    assert(!pal_win31_vdd_text_export(s,ref,&base,ram));
    assert(pal_win31_vdd_text_commit(s,ref,&base,ram) && private_ticks==ticks);
    for(i=0;i<sizeof(ram);++i) {
        rg_offset off=(i&1u)*plane+(i&~1u);
        assert(ram[i]==original[off]);
        ram[i]^=(rg_u8)(1u+i%255u);
    }
    assert(!pal_win31_vdd_text_commit(s,stale,&base,ram));
    g->storage.image.regs.seq[2]^=1;
    assert(!pal_win31_vdd_text_commit(s,ref,&base,ram));
    g->storage.image.regs.seq[2]^=1;
    life_memory[plane+4094]^=1;
    assert(!pal_win31_vdd_text_commit(s,ref,&base,ram));
    life_memory[plane+4094]^=1;
    assert(!memcmp(original,life_memory,capacity) && private_ticks==ticks);
    assert(pal_win31_vdd_text_commit(s,ref,&base,ram) && private_ticks==ticks+1);
    for(i=0;i<sizeof(ram);++i) original[(i&1u)*plane+(i&~1u)]=ram[i];
    assert(!memcmp(original,life_memory,capacity));
    assert(pal_win31_vdd_capture_text(s,g,&frame) && !memcmp(frame.cells,ram,4000));
    assert(pal_win31_vdd_text_commit(s,ref,&base,ram) && private_ticks==ticks+1);
    assert(!memcmp(&latch,&g->storage.image.latches,sizeof(latch)));
    assert(route_maps==maps && m.aperture_reads==reads && m.aperture_writes==writes);
    private_time(private_now);
}
static int sys_provider(PAL_VddSelectedConfig *cfg)
{
    if(private_case)
        return pal_win31_vdd_private_config(&private_platform,&runtime_fixture.selected.runtime,
                                             &sys_board,&sys_pages,&sys_io,0x654321UL,life_high,cfg);
    return pal_win31_vdd_system_config(&sys_platform,&runtime_fixture.selected.runtime,
                                       &sys_board,&sys_pages,&sys_io,0x654321UL,cfg);
}
static unsigned sys_entry_flags(unsigned long msg,unsigned long vm,unsigned long edx)
{
    PAL_VddControlFrame f,before;
    unsigned rc;
    memset(&f,0,sizeof(f)); f.eax=msg; f.ebx=vm; f.edx=edx; before=f;
    assert(pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_CONTROL,msg,vm,&f));
    rc=pal_win31_vdd_selected_control(&runtime_fixture.selected,
        &pal_vdd_control_context,&pal_vdd_io_context,&pal_vdd_switch_context,
        &pal_vdd_page_route,&pal_vdd_public_context,&pal_vdd_pm_context,sys_provider,&f);
    assert(pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_CONTROL));
    assert(!memcmp(&f,&before,sizeof(f)));
    return rc;
}
static unsigned sys_entry(unsigned long msg,unsigned long vm)
{
    return sys_entry_flags(msg,vm,0);
}
/* Use the actual selected native public entry, not a permissive
 * stand-in scope. All caller registers and flags must be retained. */
static void public_frame_call(unsigned ordinal,unsigned long vm,
                                unsigned long eax,int expect)
{
    PAL_VddControlFrame f,before;
    memset(&f,0xa5,sizeof(f)); f.ebx=vm; f.eax=eax;
    before=f;
    assert(pal_vdd_public_dispatch_native(ordinal,&f)==expect &&
           !memcmp(&f,&before,sizeof(f)));
}
/* A registration changes only ESI; EBX is not an input. The
 * host provider supplies a synthetic native address; exact callback
 * bytes and pointer relocation have separate assembler/packer tests. */
static void grab_lookup(unsigned long ebx,int expect)
{
    PAL_VddControlFrame f,before;
    memset(&f,0x5a,sizeof(f)); f.ebx=ebx; before=f;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_GET_GRAB_RTN,&f)==expect);
    if(expect) before.esi=0x654321UL;
    assert(!memcmp(&f,&before,sizeof(f)));
}
/* Mode 12h display shape for the stock VGA logo test only. The
 * production entry snapshot never programs from a mode table.
 * Preserve arbitrary plane content and non-text BDA metadata. */
static void splash_fixture(BootModel *b)
{
    static const rg_u8 crtc[25]={
        0x5f,0x4f,0x50,0x82,0x54,0x80,0x0b,0x3e,
        0x00,0x40,0x00,0x00,0x00,0x00,0x00,0x00,
        0xea,0x8c,0xdf,0x28,0x00,0xe7,0x04,0xe3,0xff
    };
    m.misc=0xe3; m.seq[1]=1; m.seq[2]=15; m.seq[4]=6;
    m.gc[5]=0; m.gc[6]=5; m.gc[7]=15;
    memcpy(m.crtc,crtc,sizeof(crtc));
    m.attr[0x10]|=1u; m.attr[0x12]=15u; m.mask=255u;
    b->bios.low[0]=0x12; b->bios.low[3]=0; b->bios.low[4]=0xa0;
    b->bios.low[7]=b->bios.low[8]=0;
    b->bios.high[0]=29; /* 480 / 16 - 1 */
}
static void change_entry_bda(void)
{
    sys_bda[0x449]^=1u;
}
static unsigned seed_refused;
static int refuse_owner_seed(void *cookie,const PAL_VgaContextImage *image)
{
    (void)cookie;
    assert(image && image->valid && image->regs.valid);
    ++seed_refused;
    return 0;
}
/* Exercise the selected PM entry and compare the entire saved frame. */
static void system_display_addresses(PAL_Win31VddRuntime *r)
{
    static const unsigned offsets[]={0x9600,0xffff,0,0x000c};
    rg_u8 expected[sizeof(nv_frame)];
    PAL_VddPmContext trial;
    unsigned i;
    unsigned long ports=m.io_count,reads=m.aperture_reads,writes=m.aperture_writes;
    unsigned long maps=route_maps,bda=sys_bda_stores;
    for(i=0;i<sizeof(offsets)/sizeof(offsets[0]);++i) {
        pm_frame(r);
        nv_store(0x1c,0xface000cUL); nv_store(0x10,0xbeef0000UL|offsets[i]);
        nv_store(0x14,0x43210000UL); nv_store(0x2c,0x246UL|(i&1u));
        memcpy(expected,nv_frame,sizeof(expected));
        expected[0x1c]=(rg_u8)offsets[i]; expected[0x1d]=(rg_u8)(offsets[i]>>8);
        assert(pal_vdd_pm_dispatch_native(100,NV_FRAME));
        assert(!memcmp(nv_frame,expected,sizeof(expected)) &&
               nv_stores==(unsigned)(offsets[i]!=0x000c));
    }
    for(i=0;i<5u;++i) {
        pm_frame(r); nv_store(0x1c,0x000c); nv_store(0x14,0);
        switch(i) {
        case 0: nv_store(0x1c,0x010c); break;
        case 1: nv_store(0x14,0x0100); break;
        case 2: nv_store(0x1c,0x000b); break;
        case 3: sys_platform.terminating=1; break;
        case 4: sys_platform.rejected=101; break;
        }
        trial=pal_vdd_pm_context;
        memcpy(expected,nv_frame,sizeof(expected));
        assert(pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_PM,100,NV_FRAME,0));
        assert(!pal_win31_vdd_pm_dispatch(&trial,100,NV_FRAME) && trial.failed);
        assert(pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_PM));
        assert(!nv_stores && !memcmp(nv_frame,expected,sizeof(expected)));
        sys_platform.terminating=0; sys_platform.rejected=0;
    }
    assert(ports==m.io_count && reads==m.aperture_reads && writes==m.aperture_writes &&
           maps==route_maps && bda==sys_bda_stores);
    puts("PASS: system display address notification returns only AX, preserves flags and refuses unsupported PM requests");
}
static void system_platform_test(unsigned pages,int et,int splash,int mutate)
{
    RuntimeFixture *t=&runtime_fixture;
    PAL_Win31VddRuntime *r=&t->selected.runtime;
    PAL_VddControlFrame f;
    BootModel b;
    PAL_VgaRegisterState entry_regs;
    PAL_VgaOwnerMapOps failing_ops;
    RG_VideoVmRef ref;
    rg_u8 original,cr33,cr35;
    unsigned long acc,ports,reads,writes;
    unsigned i;
    unsigned long j;
    memset(&b,0,sizeof(b)); memset(t,0,sizeof(*t));
    memset(&sys_platform,0,sizeof(sys_platform)); memset(&sys_board,0,sizeof(sys_board));
    text_fixture(&b,pages,et);
    if(splash) splash_fixture(&b);
    if(et) m.crtc[0x34]=8;
    cr33=m.crtc[0x33]; cr35=m.crtc[0x35];
    t->pages=pages; t->et=et;
    memset(sys_bda,0xb7,sizeof(sys_bda));
    memcpy(sys_bda+0x449,b.bios.low,sizeof(b.bios.low));
    memcpy(sys_bda+0x484,b.bios.high,sizeof(b.bios.high));
    sys_bda_bad=sys_bda_stores=0;
    entry_reset(et); memset(&pal_vdd_control_context,0,sizeof(pal_vdd_control_context));
    memset(&pal_vdd_io_context,0,sizeof(pal_vdd_io_context));
    memset(&pal_vdd_switch_context,0,sizeof(pal_vdd_switch_context));
    memset(&pal_vdd_public_context,0,sizeof(pal_vdd_public_context));
    memset(&pal_vdd_pm_context,0,sizeof(pal_vdd_pm_context));
    owner_route_reset(); route_single=1; bus_model=1;
    bus_linear=0x500000UL; bus_b800_linear=0x600000UL; bus_maps=bus_b800_maps=0;
    sys_pages.cookie=t; sys_pages.allocate=runtime_alloc; sys_pages.release=runtime_free;
    assert(et?pal_vdd_system_board_et4k(&sys_board):pal_vdd_system_board_vga(&sys_board));
    nv_vm=100; nv_scope_ok=1;
    reads=m.aperture_reads; writes=m.aperture_writes;
    /* Configuration must originate from real critical-init ingress. */
    assert(!sys_provider(&chosen) && !sys_platform.runtime);
    if(private_case) {
        PAL_VddGuestRecord *g=&private_platform.guest;
        memset(&private_platform,0,sizeof(private_platform));
        private_ticks=0; private_now=0xffffffffUL;
        private_platform.system_ms=private_clock;
        b8_maps=b8_closed=b8_free=b8_detached=0;
        private_platform.text_page.map=b8_map;
        private_platform.text_page.close=b8_close;
        private_platform.text_page.nul=b8_nul;
        private_platform.text_page.frame=b8_frame;
        sys_pages.allocate=private_alloc; sys_pages.release=private_free;
        life_allocs=life_frees=life_free_failures=life_stores=0;
        instance_calls=instance_fail=0;
        assert(sys_entry(PAL_VM_SYS_CRITICAL_INIT,0)==PAL_VDD_CONTROL_OK);
        assert(r->config.private_lab && r->session.runtime==r && !r->config.system_only);
        assert(sys_entry(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_OK && instance_calls==4);
        assert(sys_entry(PAL_VM_INIT_COMPLETE,100)==PAL_VDD_CONTROL_OK);
        assert(sys_entry(PAL_VM_SYS_VM_INIT,100)==PAL_VDD_CONTROL_OK && r->booted);
        assert(r->session.startup_high==NV_HIGH && private_platform.seed.valid);
        for(i=0;i<2;++i) {
            route_single=0;
            assert(sys_entry(PAL_VM_CREATE,101)==PAL_VDD_CONTROL_OK);
            assert(sys_entry(PAL_VM_RESUME,101)==PAL_VDD_CONTROL_OK && !g->critical);
            memset(life_page,0xa5,sizeof(life_page));
            memcpy(life_page+0x449,private_platform.seed.bios.low,30);
            memcpy(life_page+0x484,private_platform.seed.bios.high,7);
            if(!i) life_page[0x48a]^=1;
            switched_active=1; nv_vm=vap_current=101;
            assert(sys_entry(PAL_VM_CRITICAL_INIT,101)==(i?PAL_VDD_CONTROL_OK:PAL_VDD_CONTROL_VETO));
            assert(!life_stores && g->critical==i);
            if(i) {
                assert(sys_entry(PAL_VM_INIT,101)==PAL_VDD_CONTROL_OK);
                public_frame_call(PAL_VDD_SET_VM_TYPE,101,0,0);
                public_frame_call(PAL_VDD_SET_VM_TYPE,101,1,1);
                assert(g->update_timer==24);
                public_frame_call(PAL_VDD_CHECK_UPDATE_SOON,101,0,1);
                assert(g->update_timer==23 && g->polls_left==4);
                acc=0;
                assert(pal_vdd_io_dispatch_native(&acc,101,PAL_WIN31_IO_BYTE_IN,0x3cc));
                assert(rg_video_map_guest(&r->map,g->storage.entry.ref));
                assert(private_ticks==1);
                private_time(0xffffffffUL);
                public_frame_call(PAL_VDD_GET_MOD_TIME,100,0,0);
                private_now=0; acc=0x0e;
                assert(pal_vdd_io_dispatch_native(&acc,101,PAL_WIN31_IO_BYTE_OUT,0x3d4));
                private_now=17;
                private_time(0);
                assert(private_ticks==2);
                /* Exercise the separate instruction path first. */
                assert(r->page->map_text==pal_text_map);
                r->page->map_text=0;
                private_text_access(g->storage.entry.ref);
                r->page->map_text=pal_text_map;
                private_ram_page(&r->session,g);
                if(b8_fail==1) {
                    assert(!pal_vdd_page_resolve_native(0xb8,101));
                    assert(r->failed && private_platform.text_page.failed && !b8_free);
                    puts("PASS: wrong B800 PFN quarantined with RAM retained");
                    route_mode=bus_model=0; fence_reset(); return;
                }
                assert(pal_vdd_page_resolve_native(0xb8,101));
                assert(r->page->completion==PAL_WIN31_PAGE_TEXT_RAM && b8_maps==1);
                if(!et) {
                    unsigned cell;
                    for(cell=2;cell<4000;cell+=2) {
                        b8_ram[cell]=32; b8_ram[cell+1]=7;
                    }
                }
                b8_ram[0]=0x50; b8_ram[1]=0x1e;
                mapped_delivery(&r->session,g,et);
                acc=0x0f;
                if(b8_fail==2) {
                    assert(!pal_vdd_io_dispatch_native(&acc,101,PAL_WIN31_IO_BYTE_OUT,0x3d4));
                    assert(r->failed && private_platform.text_page.failed && !b8_free);
                    puts("PASS: B800 closure readback failure blocks port and release");
                    route_mode=bus_model=0; fence_reset(); return;
                }
                assert(pal_vdd_io_dispatch_native(&acc,101,PAL_WIN31_IO_BYTE_OUT,0x3d4));
                assert(b8_closed==1 && life_memory[0]==0x50 &&
                       life_memory[g->storage.store.capacity/4UL]==0x1e);
                assert(pal_vdd_page_resolve_native(0xb8,101) && b8_ram[0]==0x50);
                b8_ram[4094]=0x47;
                switched_active=0; nv_vm=vap_current=100;
                assert(sys_entry(PAL_VM_SUSPEND,101)==PAL_VDD_CONTROL_OK);
                assert(b8_closed==2 && life_memory[4094]==0x47 && !b8_free);
                assert(sys_entry(PAL_VM_RESUME,101)==PAL_VDD_CONTROL_OK);
                switched_active=1; nv_vm=vap_current=101;
                assert(pal_vdd_page_resolve_native(0xb8,101) && b8_ram[4094]==0x47);
                b8_ram[2]=0x52;
                assert(sys_entry(PAL_VM_TERMINATE,101)==PAL_VDD_CONTROL_OK);
                assert(b8_closed==3 && life_memory[2]==0x52 && !b8_free);
                assert(!g->update_timer && !g->update_ticket);
                switched_active=0; nv_vm=vap_current=100;
                assert(sys_entry(PAL_VM_SUSPEND,101)==PAL_VDD_CONTROL_OK);
            }
            switched_active=0; nv_vm=vap_current=100;
            if(i && b8_fail==3) {
                assert(sys_entry(PAL_VM_NOT_EXECUTABLE,101)==PAL_VDD_CONTROL_FATAL);
                assert(r->failed && private_platform.text_page.failed &&
                       private_platform.text_page.linked && !b8_free);
                puts("PASS: NUL remap retained the old frame, B800 RAM quarantined");
                route_mode=bus_model=0; fence_reset(); return;
            }
            assert(sys_entry(PAL_VM_NOT_EXECUTABLE,101)==PAL_VDD_CONTROL_OK);
            assert(!b8_free && b8_detached==i && !private_platform.text_page.linked);
            assert(!i || private_platform.text_page.handle==0x6000UL);
            assert(sys_entry(PAL_VM_DESTROY,101)==PAL_VDD_CONTROL_OK);
            route_single=1;
            assert(b8_free==i && b8_detached==i && b8_closed==4*i);
            assert(life_frees==i+1 && !g->storage.phase &&
                   rg_video_map_physical(&r->map,r->system.entry.ref));
        }
        assert(sys_entry(PAL_VM_SYS_VM_TERMINATE,100)==PAL_VDD_CONTROL_OK);
        assert(sys_entry(PAL_VM_SYSTEM_EXIT,0)==PAL_VDD_CONTROL_OK);
        assert(private_platform.desktop.restored && t->free_count==1 && !r->registry.head);
        assert(sys_entry(PAL_VM_SYS_CRITICAL_EXIT,0)==PAL_VDD_CONTROL_OK);
        route_mode=bus_model=0; fence_reset();
        puts(et?"PASS: ET4000AX private guest platform, mapped display delivery, stale callback, detach then free":
                "PASS: VGA private guest platform, mapped display delivery, stale callback, detach then free");
        return;
    }
    assert(sys_entry(PAL_VM_SYS_CRITICAL_INIT,0)==PAL_VDD_CONTROL_OK &&
           r->config.system_only && !r->session.runtime && entry_assigned && !entry_pages);
    memset(&f,0,sizeof(f)); f.eax=0xaabb0000UL;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_GET_VERSION,&f) && f.eax==0xaabb0100UL);
    grab_lookup(100,0);
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,1,0);
    assert(!pal_vdd_public_context.system_hidden);
    assert(sys_entry(PAL_VM_DEVICE_INIT,100)==PAL_VDD_CONTROL_OK && r->prepared &&
           t->allocs==1 && m.aperture_reads==reads && m.aperture_writes==writes);
    ref=r->system.entry.ref;
    ports=m.io_count;
    assert(r->control->stage==PAL_VDD_START_HOOKED);
    assert(sys_entry(PAL_VM_BEGIN_PM_APP,100)==PAL_VDD_CONTROL_VETO);
    assert(sys_entry(PAL_VM_END_PM_APP,100)==PAL_VDD_CONTROL_OK);
    assert(!r->failed && r->control->stage==PAL_VDD_START_HOOKED);
    grab_lookup(0,0);
    /* Device_Init broadcast: the system entry exists but VRAM has
     * not been captured and no physical owner is granted. */
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,1,1);
    assert(pal_vdd_public_context.system_hidden);
    public_frame_call(PAL_VDD_HIDE_CURSOR,101,0,0);
    route_single=0;
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,0,0);
    route_single=1;
    vap_current=101;
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,0,0);
    vap_current=100;
    fence_reentry=1;
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,0,0);
    fence_reentry=0;
    r->system.entry.ref.generation=2;
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,0,0);
    r->system.entry.ref=ref;
    r->control->busy=1;
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,0,0);
    r->control->busy=0;
    r->page->busy=1;
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,0,0);
    r->page->busy=0;
    r->switcher->busy=1;
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,0,0);
    r->switcher->busy=0;
    assert(pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_IO,100,0x3cc,0));
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,0,0);
    assert(!pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_IO));
    public_frame_call(PAL_VDD_SET_VM_TYPE,100,0,0);
    public_frame_call(PAL_VDD_CHECK_UPDATE_SOON,100,0,0);
    assert(pal_vdd_public_context.system_hidden);
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,0,1);
    assert(!pal_vdd_public_context.system_hidden);
    public_frame_call(PAL_VDD_SET_HCUR_TRACK,100,0,1);
    assert(pal_vdd_public_context.system_track);
    memset(&f,0,sizeof(f)); f.ebx=100;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_QUERY_ACCESS,&f) && (f.eflags&1UL));
    assert(sys_entry(PAL_VM_INIT_COMPLETE,100)==PAL_VDD_CONTROL_OK);
    assert(r->control->stage==PAL_VDD_START_CHECKED);
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,0x80000000UL,1);
    assert(pal_vdd_public_context.system_hidden && pal_vdd_public_context.system_track &&
           !r->booted && r->map.phase==RG_MAP_UNINITIALIZED &&
           rg_video_vm_bootstrap_eligible(&r->registry,ref) && !r->owner.current &&
           !rg_video_map_physical(&r->map,ref) && !r->system.slot.snapshot_serial &&
           m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes && !route_maps &&
           !sys_bda_stores && t->allocs==1);
    puts("PASS: native startup cursor metadata, exact creating lifetime, phase and scope, no physical grant or aperture access");

    /* PTE and aliased-data mismatch refused before any publication. */
    memset(&f,0,sizeof(f)); f.eax=PAL_VM_SYS_VM_INIT; f.ebx=100;
    assert(pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_CONTROL,f.eax,f.ebx,&f));
    sys_bda_bad=1;
    assert(!r->config.boot_authorize(r->config.cookie,ref) && !sys_platform.entry_bios_valid);
    sys_bda_bad=2;
    assert(!r->config.boot_authorize(r->config.cookie,ref) && !sys_platform.entry_bios_valid);
    sys_bda_bad=0;
    assert(pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_CONTROL));
    if(mutate==2) {
        /* Inject only the map seed callback after the actual selected
         * board binds. Physical capture and restoration still run. */
        failing_ops=*r->owner_map.ops;
        failing_ops.seed=refuse_owner_seed;
        r->owner_map.ops=&failing_ops;
        seed_refused=0;
        assert(sys_entry(PAL_VM_SYS_VM_INIT,100)==PAL_VDD_CONTROL_FATAL);
        assert(seed_refused==1 && r->system.image.valid &&
               r->system.slot.snapshot_serial==1 &&
               r->failed && !r->booted && r->map.phase==RG_MAP_FAULT &&
               r->map.last_owner_result==RG_VIDEO_RESTORE_FAILED &&
               !rg_video_map_physical(&r->map,ref) && !route_maps &&
               !r->owner_map.regs && !r->owner_map.valid &&
               !r->context.scratch.known && r->bus.phase==PAL_VDD_BUS_FAULT);
        route_mode=bus_model=0; fence_reset();
        puts("PASS: selected system restore with rejected owner-map seed cannot publish ownership or grant a page");
        return;
    }
    if(mutate==1) {
        nv_mem_hook=change_entry_bda;
        assert(sys_entry(PAL_VM_SYS_VM_INIT,100)==PAL_VDD_CONTROL_FATAL);
        assert(r->failed && !r->booted && r->map.phase==RG_MAP_FAULT &&
               !rg_video_map_physical(&r->map,ref) && !sys_bda_stores &&
               !route_maps && !nv_mem_hook && !r->session.runtime);
        route_mode=bus_model=0; fence_reset();
        puts("PASS: changed entry BDA during capture/replay prevents system route publication");
        return;
    }
    assert(sys_entry(PAL_VM_SYS_VM_INIT,100)==PAL_VDD_CONTROL_OK && r->booted &&
           sys_platform.entry_bios_valid && !r->session.runtime && r->system.slot.snapshot_serial==1 &&
           rg_video_map_physical(&r->map,ref));
    assert(pal_vga_owner_map_epoch_status(&r->owner_map)==PAL_VGA_EPOCH_READY);
    if(mutate==3) {
        /* Reproduce the no-shadow variant of the native 75:00 result,
         * while owner association and system lifetime are still live. */
        r->owner_map.regs=0;
        writes=m.aperture_writes; reads=m.aperture_reads;
        assert(!pal_vdd_page_resolve_native(0xa0,100) &&
               r->page->failure==PAL_PAGE_FAIL_ADMISSION &&
               r->page->admission==PAL_VGA_ADMIT_UNPROVEN &&
               pal_win31_vdd_page_layout_diagnostic(r->page,0xa0)==0x7ea003UL &&
               !route_maps && m.aperture_writes==writes && m.aperture_reads==reads &&
               r->bus.phase==PAL_VDD_BUS_IDLE);
        route_mode=bus_model=0; fence_reset();
        puts("PASS: lost native owner shadow after bootstrap refuses page before VMM map, exact missing-epoch diagnostic");
        return;
    }
    assert(pal_vdd_public_context.system_hidden && pal_vdd_public_context.system_track);
    assert(!memcmp(&sys_platform.entry_bios,&b.bios,sizeof(b.bios)));
    assert((r->system.image.regs.attr[0x10]&1u)==(unsigned)splash);
    system_display_addresses(r);
    entry_regs=r->system.image.regs;
    check_live(&entry_regs,0);
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    grab_lookup(0,1);
    grab_lookup(100,1);
    grab_lookup(101,1); /* unspecified EBX is not authority */
    grab_lookup(0xdeadbeefUL,1);
    route_single=0; grab_lookup(0,0); route_single=1;
    vap_current=101; grab_lookup(100,0); vap_current=100;
    fence_reentry=1; grab_lookup(0,0); fence_reentry=0;
    r->control->busy=1; grab_lookup(0,0); r->control->busy=0;
    r->page->busy=1; grab_lookup(0,0); r->page->busy=0;
    r->switcher->busy=1; grab_lookup(0,0); r->switcher->busy=0;
    r->system.entry.ref.generation=2; grab_lookup(0,0);
    r->system.entry.ref=ref;
    assert(pal_vdd_public_context.system_hidden &&
           pal_vdd_public_context.system_track && !sys_bda_stores &&
           t->allocs==1 && r->system.slot.snapshot_serial==1 &&
           m.io_count==ports && m.aperture_reads==reads &&
           m.aperture_writes==writes);
    puts("PASS: system-only grab lookup has no VM input, returns exact resident endpoint only in live scope; no image, event or hardware action");
    /* Protected-mode apps are clients within a VM, not new VMs.
     * Multiple and mixed 16/32-bit notices never change the owner,
     * bus/producer, route publication, original snapshot or leases. */
    {
        unsigned long maps=route_maps;
        RG_VideoMapPhase phase=r->map.phase;
        assert(sys_entry_flags(PAL_VM_BEGIN_PM_APP,100,0)==PAL_VDD_CONTROL_OK);
        assert(sys_entry_flags(PAL_VM_BEGIN_PM_APP,100,1)==PAL_VDD_CONTROL_OK);
        assert(sys_entry_flags(PAL_VM_END_PM_APP,100,1)==PAL_VDD_CONTROL_OK);
        assert(sys_entry_flags(PAL_VM_END_PM_APP,100,0)==PAL_VDD_CONTROL_OK);
        assert(sys_entry(PAL_VM_BEGIN_PM_APP,0)==PAL_VDD_CONTROL_VETO);
        assert(sys_entry(PAL_VM_BEGIN_PM_APP,101)==PAL_VDD_CONTROL_VETO);
        route_single=0;
        assert(sys_entry(PAL_VM_BEGIN_PM_APP,100)==PAL_VDD_CONTROL_VETO);
        route_single=1; vap_current=101;
        assert(sys_entry(PAL_VM_BEGIN_PM_APP,100)==PAL_VDD_CONTROL_VETO);
        vap_current=100; fence_reentry=1;
        assert(sys_entry(PAL_VM_BEGIN_PM_APP,100)==PAL_VDD_CONTROL_VETO);
        fence_reentry=0;
        r->system.entry.ref.generation=2;
        assert(sys_entry(PAL_VM_BEGIN_PM_APP,100)==PAL_VDD_CONTROL_VETO);
        r->system.entry.ref=ref;
        /* End is no-op even for cleanup of an unadmitted start.
         * No app state exists and the VM handle is never dereferenced. */
        assert(sys_entry(PAL_VM_END_PM_APP,101)==PAL_VDD_CONTROL_OK);
        assert(sys_entry(PAL_VM_END_PM_APP,0)==PAL_VDD_CONTROL_OK);
        assert(!r->failed && r->booted && r->control->stage==PAL_VDD_START_SYSTEM &&
               r->map.phase==phase && rg_video_map_physical(&r->map,ref) &&
               rg_video_producer_drained(&r->producer,&r->registry) &&
               !r->switcher->handle && r->bus.phase==PAL_VDD_BUS_IDLE);
        assert(!sys_bda_stores && t->allocs==1 && !t->free_count &&
               r->system.slot.snapshot_serial==1 && route_maps==maps &&
               m.io_count==ports && m.aperture_reads==reads &&
               m.aperture_writes==writes && !r->session.runtime &&
               pal_vdd_public_context.system_hidden && pal_vdd_public_context.system_track);
        puts("PASS: system PM app begin/end notification pair, current exact VM, 16/32-bit clients, foreign/stale start veto, no video or lifecycle change");
    }
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,0,1);
    assert(!pal_vdd_public_context.system_hidden);
    for(i=0;i<4u;++i) assert(!memcmp(runtime_memory+i*pages*BANK_SIZE,m.plane[i],pages*BANK_SIZE));
    ports=m.io_count; reads=m.aperture_reads; writes=m.aperture_writes;
    public_frame_call(PAL_VDD_CHECK_UPDATE_SOON,100,0,1);
    public_frame_call(PAL_VDD_CHECK_UPDATE_SOON,101,0,0);
    r->system.entry.ref.generation=2;
    public_frame_call(PAL_VDD_CHECK_UPDATE_SOON,100,0,0);
    r->system.entry.ref=ref;
    assert(m.io_count==ports && m.aperture_reads==reads && m.aperture_writes==writes);
    puts("PASS: full-screen update hint preserves the caller frame and performs no video I/O; foreign and stale lifetimes refused");
    /* No manufactured scheduler authority. Foreign VM in the actual
     * VMM roster refuses platform scope even with valid ingress. */
    assert(!r->config.fence_scope(r->config.cookie,100));
    assert(pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_IO,100,0x3cc,0));
    assert(r->config.fence_scope(r->config.cookie,100));
    route_single=0;
    assert(!r->config.fence_scope(r->config.cookie,100));
    route_single=1;
    memset(&f,0,sizeof(f)); f.ebx=100;
    assert(pal_vdd_public_dispatch_native(PAL_VDD_QUERY_ACCESS,&f) && (f.eflags&1UL));
    assert(pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_IO));
    assert(pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_IO,100,0x3cc,0));
    assert(!pal_win31_vdd_ingress_enter(PAL_VDD_INGRESS_PAGE,100,0xa0,0));
    assert(!pal_win31_vdd_ingress_leave(PAL_VDD_INGRESS_IO));
    /* Native owner path: actual I/O completion plus normal mapped
     * A000 graphics or B800 text page. Changing desktop must never
     * overwrite the captured entry state. */
    acc=0xaabbcc00UL;
    assert(pal_vdd_io_dispatch_native(&acc,100,PAL_WIN31_IO_BYTE_IN,0x3cc));
    assert(pal_vdd_page_resolve_native(splash?0xa0u:0xb8u,100));
    original=m.plane[0][0]; m.plane[0][0]^=0xffu;
    /* Change a live VGA register as well as all BIOS video bytes. */
    acc=0x00000102UL;
    assert(pal_vdd_io_dispatch_native(&acc,100,PAL_WIN31_IO_WORD_OUT,0x3c4));
    assert(m.seq[2]!=entry_regs.seq[2]);
    if(et) {
        m.allow_owner_ext=1;
        acc=((unsigned long)(m.seq[1]|0x20u)<<8)|1u;
        assert(pal_vdd_io_dispatch_native(&acc,100,PAL_WIN31_IO_WORD_OUT,0x3c4));
        acc=((unsigned long)(cr33^3u)<<8)|0x33u;
        assert(pal_vdd_io_dispatch_native(&acc,100,PAL_WIN31_IO_WORD_OUT,crtc_port()));
        acc=((unsigned long)(cr35^0x10u)<<8)|0x35u;
        assert(pal_vdd_io_dispatch_native(&acc,100,PAL_WIN31_IO_WORD_OUT,crtc_port()));
        assert(m.crtc[0x33]==(cr33^3u) && m.crtc[0x35]==(cr35^0x10u));
        assert(pal_vdd_page_resolve_native(splash?0xa0u:0xb8u,100));
    }
    for(i=0;i<sizeof(b.bios.low);++i) sys_bda[0x449+i]^=0x55u;
    for(i=0;i<sizeof(b.bios.high);++i) sys_bda[0x484+i]^=0x33u;
    sys_bda[0x448]=0x45; sys_bda[0x467]=0x67; sys_bda[0x48b]=0x89;
    memcpy(sys_bda_expected,sys_bda,sizeof(sys_bda));
    memcpy(sys_bda_expected+0x449,b.bios.low,sizeof(b.bios.low));
    memcpy(sys_bda_expected+0x484,b.bios.high,sizeof(b.bios.high));
    /* New VM veto and exact stopped/destroyed cleanup; no hardware
     * grant or extra lease even if the transient handle is in roster. */
    route_single=0;
    assert(sys_entry(PAL_VM_CREATE,101)==PAL_VDD_CONTROL_VETO && sys_platform.rejected==101);
    assert(sys_entry(PAL_VM_NOT_EXECUTABLE,101)==PAL_VDD_CONTROL_OK);
    assert(sys_entry(PAL_VM_DESTROY,101)==PAL_VDD_CONTROL_OK && !sys_platform.rejected);
    route_single=1;
    assert(sys_entry(PAL_VM_SET_DEVICE_FOCUS,100)==PAL_VDD_CONTROL_OK &&
           !pal_vdd_switch_context.handle && r->system.slot.snapshot_serial==1);
    assert(sys_entry(PAL_VM_SYS_VM_TERMINATE,100)==PAL_VDD_CONTROL_OK &&
           sys_platform.terminating && !r->native.closed);
    assert(sys_entry(PAL_VM_END_PM_APP,100)==PAL_VDD_CONTROL_OK &&
           sys_platform.terminating && !r->native.closed);
    acc=0; assert(pal_vdd_io_dispatch_native(&acc,100,PAL_WIN31_IO_BYTE_IN,0x3cc));
    assert(sys_entry(PAL_VM_SYSTEM_EXIT,0)==PAL_VDD_CONTROL_OK &&
           sys_platform.restored && sys_platform.exited && r->entry_restored &&
           r->native.closed && !r->booted && t->free_count==1 && !r->registry.head &&
           r->bus.phase==PAL_VDD_BUS_CLOSED && sys_bda_stores==10);
    assert(m.plane[0][0]==original && !memcmp(sys_bda,sys_bda_expected,sizeof(sys_bda)));
    check_live(&entry_regs,0);
    assert(m.crtc[0x33]==cr33 && m.crtc[0x35]==cr35);
    /* Restore ALL entry bytes, not just the visible text or logo. */
    for(i=0;i<4u;++i)
        for(j=0;j<pages*BANK_SIZE;++j)
            assert(m.plane[i][j]==runtime_memory[i*pages*BANK_SIZE+j]);
    assert(sys_entry(PAL_VM_SYS_CRITICAL_EXIT,0)==PAL_VDD_CONTROL_OK);
    grab_lookup(0,0);
    public_frame_call(PAL_VDD_CHECK_UPDATE_SOON,100,0,0);
    public_frame_call(PAL_VDD_HIDE_CURSOR,100,1,0);
    assert(!pal_vdd_public_context.system_hidden);
    route_mode=bus_model=0; fence_reset();
    puts(splash?"PASS: native system entry graphics logo, direct owner graphics page, full entry registers/VRAM/BDA restored, DOS VM veto and native lease release":
                "PASS: native system entry text, direct owner text page, full entry registers/VRAM/BDA restored, DOS VM veto and native lease release");
}

int main(int argc,char **argv)
{
    /* Real native board factories bind one resident instance per
     * process/session. Run alternate initial states in fresh processes
     * rather than adding a reset backdoor to production bindings. */
    if(argc==2 && !strcmp(argv[1],"--private-bad-frame")) {
        private_case=1; b8_fail=1;
        system_platform_test(1,0,0,0);
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--private-bad-detach")) {
        private_case=1; b8_fail=3;
        system_platform_test(4,1,0,0);
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--private-bad-close")) {
        private_case=1; b8_fail=2;
        system_platform_test(4,1,0,0);
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--private-platform")) {
        private_case=1;
        system_platform_test(1,0,0,0); system_platform_test(4,1,0,0);
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--bios-instance")) {
        for(switched_test=SW_OK;switched_test<=SW_LAST;++switched_test) {
            session_tests(1,0,0); session_tests(4,1,0);
        }
        puts("PASS: switched BIOS writes confined to 37 bytes, VGA and ET4000AX");
        puts("PASS: read-only match, mismatch veto and single-byte repair");
        puts("PASS: startup alias, frame identity, control frame, roster and reentry guards");
        puts("PASS: guest roster admission, veto cleanup, suspend/resume, destroy and handle reuse");
        puts("PASS: wrong VM, missing ownership, descriptor, low mismatch, remap, VM loss and corrupt readback vetoed");
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--windowed-update")) {
        session_tests(1,0,0); session_tests(4,1,0);
        instance_fail=3; session_tests(1,0,0);
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--owner-profile-reset")) {
        coverage_profile_reset();
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--system-entry-splash")) {
        system_platform_test(1,0,1,0); system_platform_test(4,1,1,0);
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--system-entry-bda-fault")) {
        system_platform_test(1,0,1,1);
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--system-entry-seed-fault")) {
        system_platform_test(1,0,1,2); system_platform_test(4,1,1,2);
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"--system-entry-no-shadow")) {
        system_platform_test(1,0,1,3); system_platform_test(4,1,1,3);
        return 0;
    }
    assert(argc==1);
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
    entry_control_tests(); text_bus_mapping_tests();
    v86_decoder_tests();
    win31_io_dispatch(1,0); win31_io_dispatch(4,1);
    puts("PASS: byte MOV completion against private IBM/ET4K images, exact IP/registers, wrong-page/stale/code refusals, backing fault without retirement");
    switch_tests(1,0); switch_tests(4,1);
    owner_port_tests(1,0); owner_port_tests(4,1);
    coverage_owner_capture(1,0); coverage_owner_capture(4,1);
    page_diagnostic_tests(1,0); page_diagnostic_tests(4,1);
    live_owner_byte(1,0); live_owner_byte(4,1);
    native_owner_instruction(1,0); native_owner_instruction(4,1);
    nv_router_paths(1,0); nv_router_paths(4,1);
    runtime_boot_tests(1,0); runtime_boot_tests(4,1);
    native_routed_owner(0,0); native_routed_owner(1,0);
    native_routed_owner(0,1); native_routed_owner(1,1);
    coverage_inactive_writes(1,0); coverage_inactive_writes(4,1);
    coverage_passive_probes(1,0); coverage_passive_probes(4,1);
    coverage_inactive_window(1,0); coverage_inactive_window(4,1);
    coverage_routed(1,0); coverage_routed(4,1); coverage_packed();
    coverage_standard_exhaustion(); coverage_readback_admission();
    coverage_mode_transition(1,0); coverage_mode_transition(4,1);
    coverage_reset_recheck(); coverage_profile_reset(); coverage_attr_repeats(); coverage_setup_key_disable(); coverage_extended_config(); coverage_owner_key(); coverage_inventory_reads(); coverage_control_write(); coverage_cr31(); coverage_seq_controls(); coverage_crtc_controls();
    direct_capture_readonly(1,0); direct_capture_readonly(4,1);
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
    session_tests(1,0,0); session_tests(4,1,0);
    session_tests(1,0,1); session_tests(4,1,1);
    dos_text_seed(1,0,1);
    system_platform_test(1,0,0,0); system_platform_test(4,1,0,0);
    puts("PASS: independent firmware text startup seed, matching BIOS data, active glyphs only, full clean private VRAM, backing faults and recycled guest isolation");
    return 0;
}
