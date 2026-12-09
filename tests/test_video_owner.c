/* SPDX-License-Identifier: Apache-2.0 */
#include "rg_video_owner.h"
#include "sim_bank.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Three banks with a partial final bank; visible image is deliberately
 * much smaller than the complete physical store. Host simulation only. */
#define CAPACITY (2UL * PAL_BANK_SIZE + 17UL)
#define VISIBLE (PAL_BANK_SIZE + 9UL)
#define NCTX 3

typedef struct VideoImage {
    rg_u8 regs[64];                  /* representative VGA/extension state */
    rg_u8 dac[256 * 3];
    unsigned cursor;
    unsigned mode;
    rg_offset bank;
    rg_u8 vram[CAPACITY];
} VideoImage;

typedef enum Injection { NONE, QUIESCE, CAPTURE, RESTORE, RESET } Injection;

typedef struct Machine {
    RG_VideoOwner owner;
    RG_VideoContext ctx[NCTX];
    RG_VideoContext unattached;
    VideoImage saved[NCTX];
    VideoImage live;
    PAL_BankSim bank;
    Injection fail;
    unsigned pending, timer, event_count;
    char events[16];
} Machine;

static Machine m;
static VideoImage expected[NCTX];

static void event(Machine *v, char code)
{
    unsigned i;
    assert(v->owner.phase == RG_VIDEO_SWITCHING);
    assert(v->owner.current == NULL);
    for (i = 0; i < NCTX; ++i) {
        assert(!rg_video_can_physical(&v->ctx[i]));
        assert(!rg_video_can_virtual(&v->ctx[i]));
    }
    /* Queries are safe, nested operations must not mutate transaction. */
    assert(rg_video_switch(&v->owner, &v->ctx[2]) == RG_VIDEO_BUSY);
    assert(rg_video_switch(&v->owner, NULL) == RG_VIDEO_BUSY);
    assert(rg_video_recover(&v->owner) == RG_VIDEO_BUSY);
    assert(rg_video_detach(&v->ctx[0]) == RG_VIDEO_BUSY);
    assert(rg_video_set_saved(&v->ctx[1], 0) == RG_VIDEO_BUSY);
    assert(rg_video_attach(&v->owner, &v->unattached, &v->live) == RG_VIDEO_BUSY);
    assert(v->event_count + 1 < sizeof(v->events));
    v->events[v->event_count++] = code;
    v->events[v->event_count] = 0;
}

static int drain(void *hardware, void *storage)
{
    Machine *v = hardware;
    (void)storage;
    event(v, 'Q');
    if (v->fail == QUIESCE)
        return 0;
    /* Draining an asynchronous writer changes even offscreen VRAM. */
    if (v->pending) {
        rg_offset bank = v->bank.current_bank;
        pal_bank_write(&v->bank, CAPACITY - 1, (rg_u8)v->pending);
        v->bank.current_bank = bank;
    }
    v->pending = 0;
    v->timer = 0;
    return 1;
}

static int capture(void *hardware, void *storage)
{
    Machine *v = hardware;
    VideoImage *s = storage;
    rg_offset i;
    event(v, 'C');
    assert(!v->pending && !v->timer);
    s->bank = v->bank.current_bank;
    memcpy(s->regs, v->live.regs, sizeof(s->regs));
    memcpy(s->dac, v->live.dac, sizeof(s->dac));
    s->mode = v->live.mode;
    s->cursor = v->live.cursor;
    for (i = 0; i < CAPACITY; ++i) {
        s->vram[i] = pal_bank_read(&v->bank, i);
        if (v->fail == CAPTURE && i == VISIBLE)
            return 0; /* incomplete image, mapping may be changed */
    }
    v->bank.current_bank = s->bank;
    return 1;
}

static int restore(void *hardware, const void *storage)
{
    Machine *v = hardware;
    const VideoImage *s = storage;
    rg_offset i;
    event(v, 'R');
    assert(!v->pending && !v->timer);
    memcpy(v->live.regs, s->regs, sizeof(s->regs));
    memcpy(v->live.dac, s->dac, sizeof(s->dac));
    v->live.mode = s->mode;
    v->live.cursor = s->cursor;
    for (i = 0; i < CAPACITY; ++i) {
        pal_bank_write(&v->bank, i, s->vram[i]);
        if (v->fail == RESTORE && i == VISIBLE)
            return 0; /* partial physical write */
    }
    /* Simulated readback verification before issuing a grant. */
    for (i = 0; i < CAPACITY; ++i)
        if (pal_bank_read(&v->bank, i) != s->vram[i])
            return 0;
    v->bank.current_bank = s->bank;
    return 1;
}

static int reset(void *hardware)
{
    Machine *v = hardware;
    event(v, 'X');
    if (v->fail == RESET)
        return 0;
    memset(&v->live, 0, sizeof(v->live));
    v->bank.current_bank = 0;
    v->pending = v->timer = 0;
    return 1;
}

static const RG_VideoOps ops = { drain, capture, restore, reset };

static void seed(VideoImage *s, unsigned n)
{
    rg_offset i;
    memset(s, 0, sizeof(*s));
    s->mode = n + 3;
    s->cursor = n + 123;
    s->bank = n % 3;
    for (i = 0; i < sizeof(s->regs); ++i)
        s->regs[i] = (rg_u8)(i + n * 73U);
    for (i = 0; i < sizeof(s->dac); ++i)
        s->dac[i] = (rg_u8)((i * n + 3) & 63);
    for (i = 0; i < CAPACITY; ++i)
        s->vram[i] = (rg_u8)(i * (n + 1) + (i / PAL_BANK_SIZE) * n);
}

static void setup_with_ops(const RG_VideoOps *callbacks)
{
    unsigned i;
    memset(&m, 0, sizeof(m));
    pal_bank_init(&m.bank, m.live.vram, CAPACITY);
    assert(rg_video_owner_init(&m.owner, callbacks, &m) == RG_VIDEO_OK);
    for (i = 0; i < NCTX; ++i) {
        seed(&m.saved[i], i + 1);
        expected[i] = m.saved[i];
        assert(rg_video_attach(&m.owner, &m.ctx[i], &m.saved[i]) == RG_VIDEO_OK);
        assert(!rg_video_can_virtual(&m.ctx[i]));
        assert(rg_video_set_saved(&m.ctx[i], 1) == RG_VIDEO_OK);
    }
}

static void setup(void)
{
    setup_with_ops(&ops);
}

static void clear_events(void)
{
    m.event_count = 0;
    m.events[0] = 0;
}

static void check_grants(int owner)
{
    unsigned i;
    for (i = 0; i < NCTX; ++i) {
        assert(rg_video_can_physical(&m.ctx[i]) == ((int)i == owner));
        if ((int)i == owner)
            assert(!rg_video_can_virtual(&m.ctx[i]));
    }
}

static void check_live(unsigned i)
{
    const VideoImage *s = &expected[i];
    assert(m.live.mode == s->mode && m.live.cursor == s->cursor);
    assert(m.bank.current_bank == s->bank);
    assert(!memcmp(m.live.regs, s->regs, sizeof(s->regs)));
    assert(!memcmp(m.live.dac, s->dac, sizeof(s->dac)));
    assert(!memcmp(m.live.vram, s->vram, CAPACITY));
}

static void check_saved(unsigned i)
{
    assert(rg_video_can_virtual(&m.ctx[i]));
    assert(m.saved[i].mode == expected[i].mode);
    assert(m.saved[i].cursor == expected[i].cursor);
    assert(m.saved[i].bank == expected[i].bank);
    assert(!memcmp(m.saved[i].regs, expected[i].regs, sizeof(m.saved[i].regs)));
    assert(!memcmp(m.saved[i].dac, expected[i].dac, sizeof(m.saved[i].dac)));
    assert(!memcmp(m.saved[i].vram, expected[i].vram, CAPACITY));
}

static void lifecycle(void)
{
    RG_VideoOwner other;
    RG_VideoContext foreign;
    RG_VideoOps bad;
    memset(&other, 0, sizeof(other));
    memset(&foreign, 0, sizeof(foreign));
    bad = ops;
    bad.capture = NULL;
    assert(rg_video_owner_init(&other, &bad, &m) == RG_VIDEO_INVALID);
    assert(rg_video_switch(&other, NULL) == RG_VIDEO_INVALID);
    assert(!rg_video_can_physical(NULL) && !rg_video_can_virtual(&foreign));
    assert(rg_video_owner_init(&other, &ops, &m) == RG_VIDEO_OK);
    assert(rg_video_attach(&other, &foreign, &m.live) == RG_VIDEO_OK);

    setup();
    assert(rg_video_owner_init(&m.owner, &ops, &m) == RG_VIDEO_INVALID);
    assert(rg_video_attach(&other, &m.ctx[0], &m.live) == RG_VIDEO_INVALID);
    assert(rg_video_switch(&m.owner, &foreign) == RG_VIDEO_INVALID);
    assert(rg_video_switch(&m.owner, NULL) == RG_VIDEO_OK);
    assert(!m.event_count);
    assert(rg_video_switch(&m.owner, &m.ctx[0]) == RG_VIDEO_OK);
    assert(!strcmp(m.events, "R"));
    check_live(0);
    check_grants(0);
    assert(rg_video_switch(&m.owner, &m.ctx[0]) == RG_VIDEO_OK);
    assert(!strcmp(m.events, "R")); /* no re-capture on redundant request */
    assert(rg_video_detach(&m.ctx[0]) == RG_VIDEO_BUSY);
    assert(rg_video_set_saved(&m.ctx[0], 1) == RG_VIDEO_BUSY);
    assert(rg_video_set_saved(&m.ctx[1], 0) == RG_VIDEO_OK);
    assert(rg_video_switch(&m.owner, &m.ctx[1]) == RG_VIDEO_NO_SNAPSHOT);
    assert(rg_video_switch(&m.owner, &foreign) == RG_VIDEO_INVALID);
    assert(!strcmp(m.events, "R")); /* preflight didn't revoke old owner */
    check_grants(0);
    assert(rg_video_set_saved(&m.ctx[1], 1) == RG_VIDEO_OK);
    clear_events();
    assert(rg_video_switch(&m.owner, NULL) == RG_VIDEO_OK);
    assert(!strcmp(m.events, "QC"));
    check_grants(-1);
    check_saved(0);
    assert(rg_video_detach(&m.ctx[0]) == RG_VIDEO_OK);
    assert(!rg_video_can_virtual(&m.ctx[0]));
    assert(rg_video_switch(&m.owner, &m.ctx[0]) == RG_VIDEO_INVALID);
    assert(rg_video_attach(&m.owner, &m.ctx[0], &m.saved[0]) == RG_VIDEO_OK);
    assert(!rg_video_can_virtual(&m.ctx[0])); /* no inherited validity */
    assert(rg_video_detach(&foreign) == RG_VIDEO_OK);
    puts("PASS: video context lifecycle, preflight and release");
}

static void round_trips(void)
{
    unsigned i, iteration, active = 0;
    setup();
    assert(rg_video_switch(&m.owner, &m.ctx[active]) == RG_VIDEO_OK);
    for (iteration = 0; iteration < 30; ++iteration) {
        unsigned next = (active + 1) % NCTX;
        rg_offset address = PAL_BANK_SIZE - 1 + iteration;
        check_grants((int)active);
        check_live(active);
        for (i = 0; i < NCTX; ++i)
            if (i != active)
                check_saved(i);
        /* Background VM updates its private image, not physical pixels. */
        m.saved[next].vram[address] ^= 0x5a;
        expected[next].vram[address] ^= 0x5a;
        check_live(active);
        /* Foreground updates complete context, including offscreen data. */
        pal_bank_write(&m.bank, address, (rg_u8)iteration);
        expected[active].bank = m.bank.current_bank;
        expected[active].vram[address] = (rg_u8)iteration;
        m.live.regs[iteration] ^= 0x81;
        expected[active].regs[iteration] ^= 0x81;
        m.live.dac[iteration] ^= 0x1f;
        expected[active].dac[iteration] ^= 0x1f;
        ++m.live.cursor;
        ++expected[active].cursor;
        m.pending = iteration + 1;
        m.timer = 1;
        expected[active].vram[CAPACITY - 1] = (rg_u8)m.pending;
        clear_events();
        assert(rg_video_switch(&m.owner, &m.ctx[next]) == RG_VIDEO_OK);
        assert(!strcmp(m.events, "QCR"));
        check_saved(active);
        check_live(next);
        active = next;
    }
    clear_events();
    assert(rg_video_switch(&m.owner, NULL) == RG_VIDEO_OK);
    for (i = 0; i < NCTX; ++i)
        check_saved(i);
    assert(m.bank.switch_count > 30);
    puts("PASS: 30 three-context banked round trips, offscreen VRAM, registers, DAC, cursor and drained work");
}

static void failures(void)
{
    Injection inject;
    RG_VideoOps no_reset = ops;
    for (inject = QUIESCE; inject <= RESTORE; inject = (Injection)(inject + 1)) {
        RG_VideoResult result;
        setup();
        assert(rg_video_switch(&m.owner, &m.ctx[0]) == RG_VIDEO_OK);
        m.fail = inject;
        clear_events();
        result = rg_video_switch(&m.owner, &m.ctx[1]);
        assert(result == (inject == QUIESCE ? RG_VIDEO_QUIESCE_FAILED :
                          inject == CAPTURE ? RG_VIDEO_CAPTURE_FAILED :
                          RG_VIDEO_RESTORE_FAILED));
        assert(!strcmp(m.events, inject == QUIESCE ? "Q" :
                                 inject == CAPTURE ? "QC" : "QCR"));
        assert(m.owner.phase == RG_VIDEO_FAULT);
        check_grants(-1);
        assert(rg_video_can_virtual(&m.ctx[0]) == (inject == RESTORE));
        check_saved(1);
        check_saved(2);
        if (inject == RESTORE)
            check_saved(0);
        clear_events();
        assert(rg_video_switch(&m.owner, &m.ctx[1]) == RG_VIDEO_FAULTED);
        assert(rg_video_switch(&m.owner, NULL) == RG_VIDEO_FAULTED);
        assert(!m.event_count);
        m.fail = RESET;
        assert(rg_video_recover(&m.owner) == RG_VIDEO_RESET_FAILED);
        assert(m.owner.phase == RG_VIDEO_FAULT);
        check_grants(-1);
        m.fail = NONE;
        clear_events();
        assert(rg_video_recover(&m.owner) == RG_VIDEO_OK);
        assert(!strcmp(m.events, "X"));
        assert(m.owner.phase == RG_VIDEO_IDLE);
        check_grants(-1);
        if (inject != RESTORE) {
            assert(rg_video_switch(&m.owner, &m.ctx[0]) == RG_VIDEO_NO_SNAPSHOT);
            assert(!rg_video_can_virtual(&m.ctx[0]));
        }
        if (inject == RESTORE) {
            /* Known-good old image remains recoverable, not a stale grant. */
            assert(rg_video_switch(&m.owner, &m.ctx[0]) == RG_VIDEO_OK);
            check_live(0);
            check_grants(0);
            clear_events();
        }
        assert(rg_video_switch(&m.owner, &m.ctx[1]) == RG_VIDEO_OK);
        check_live(1);
        check_grants(1);
    }
    setup();
    m.fail = RESTORE; /* initial activation fails with no previous owner */
    assert(rg_video_switch(&m.owner, &m.ctx[0]) == RG_VIDEO_RESTORE_FAILED);
    check_grants(-1);
    check_saved(0);
    check_saved(1);
    check_saved(2);
    /* Failure during explicit release is not an idle success. */
    setup();
    assert(rg_video_switch(&m.owner, &m.ctx[0]) == RG_VIDEO_OK);
    clear_events();
    m.fail = CAPTURE;
    assert(rg_video_switch(&m.owner, NULL) == RG_VIDEO_CAPTURE_FAILED);
    assert(m.owner.phase == RG_VIDEO_FAULT);
    check_grants(-1);
    assert(!rg_video_can_virtual(&m.ctx[0]));
    assert(rg_video_detach(&m.ctx[0]) == RG_VIDEO_OK);
    check_saved(1);
    check_saved(2);

    /* Optional reset absent: no unsafe escape from the fault latch. */
    no_reset.reset = NULL;
    setup_with_ops(&no_reset);
    m.fail = RESTORE;
    assert(rg_video_switch(&m.owner, &m.ctx[0]) == RG_VIDEO_RESTORE_FAILED);
    assert(rg_video_recover(&m.owner) == RG_VIDEO_INVALID);
    assert(m.owner.phase == RG_VIDEO_FAULT);
    check_grants(-1);
    puts("PASS: quiesce/capture/restore/reset failures, independent images and explicit recovery");
}

int main(void)
{
    lifecycle();
    round_trips();
    failures();
    return 0;
}
