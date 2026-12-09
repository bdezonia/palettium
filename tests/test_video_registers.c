/* SPDX-License-Identifier: Apache-2.0 */
#include "vga_state.h"
#include "vga_access.h"
#include "et4k_state.h"
#include <assert.h>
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

int main(void)
{
    registers();
    extensions();
    extension_bank_restore();
    vram();
    access_roundtrips();
    access_failures();
    return 0;
}
