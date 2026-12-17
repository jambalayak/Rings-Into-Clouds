/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* A song reads four saved project slots while its runtime sequence has only two live lanes:
 * Rings maps to legacy project Track 1 and Drums to legacy project Track 4. The FUN10 four-lane
 * row remains the serialized format; chain_prepare projects it into two runtime lanes before PLAY.
 * The ISR changes only lane indices and timing parameters; editable steps stay untouched.
 * Retired project Tracks 2/3 are never sequenced by the song chain. */
typedef struct {
    step_t step[NTRK][NSTEP];
    int16_t timing[NTRK][4];
    uint8_t qnt[NTRK];                       /* each track's QUANTIZE (P_SQNT) as saved */
    motion_store_t motion;
} chain_pattern_t;
static chain_config_t chain_config;
typedef struct {
    uint8_t count, rsv[3];
    chain_live_row_t row[CHAIN_ROWS];
} chain_runtime_config_t;
static struct {
    chain_pattern_t source[4];
    chain_runtime_config_t config;
    int16_t timing[NTRK][4];                 /* legacy editable timing, restored on STOP */
    uint8_t qnt[NTRK];
    volatile uint8_t armed, running, row, remaining, defer_start;
    uint8_t lane[NPART_LIVE];                /* Rings / Drums slot for this section */
    uint8_t clk;                             /* legacy project track whose loop counts the section */
    uint8_t rec;
    uint32_t carry;
} chain;
/* a silent lane: its steps (empty: nothing plays) and its timing (a 4/4 bar of 1/16: the section's length when every
 * track is silent) */
static const step_t chain_silent[NSTEP] = {{{0}}};
#define CHAIN_SIL_LEN 16
#define CHAIN_SIL_DIV 2                      /* 1/16 */

#define ND_NONE 0u                      /* track_t nd_late / nd_early: nothing latched (seq_tick; else its seq_pos + 1) */
static void seq_release(track_t *t);
static void seq_stop(void);
static uint32_t div_samples(uint32_t div);
static uint32_t step_samples(const track_t *t, uint32_t period, uint32_t idx);

static chain_row_t chain_row_of(uint32_t slot, uint32_t repeat)   /* a section with all four tracks on one slot */
{
    chain_row_t r;
    memset(r.slot, (int)slot, sizeof r.slot);
    r.repeat = (uint8_t)repeat;
    return r;
}
static void chain_defaults(chain_config_t *c)
{
    uint32_t i;
    memset(c, 0, sizeof *c);
    for (i = 0; i < CHAIN_ROWS; i++)
        c->row[i].repeat = 1;
}
static int chain_valid(const chain_config_t *c)
{
    uint32_t i, k;
    if (c->count > CHAIN_ROWS)
        return 0;
    for (i = 0; i < c->count; i++) {
        for (k = 0; k < NTRK; k++)
            if (c->row[i].slot[k] > CHAIN_SILENT)
                return 0;
        if (!c->row[i].repeat || c->row[i].repeat > 16u)
            return 0;
    }
    return 1;
}
/* the chain of FUN6..FUN9 (rows {slot, repeat}) -> today's: each row a section with the four tracks on its slot. 0: not
 * a valid one (as chain_valid then) */
static int chain_from_v9(chain_config_t *c, const chain_v9_t *o)
{
    uint32_t i;
    chain_defaults(c);
    if (o->count > CHAIN_ROWS)
        return 0;
    for (i = 0; i < o->count; i++) {
        if (o->row[i].slot >= 4u || !o->row[i].repeat || o->row[i].repeat > 16u)
            return 0;
        c->row[i] = chain_row_of(o->row[i].slot, o->row[i].repeat);
    }
    c->count = o->count;
    return 1;
}
/* the track whose loops count section r's length: the first one not silent; every track silent: track 1 (a bar) */
static uint32_t chain_clock(const chain_row_t *r)
{
    return project_chain_clock(r);
}
/* a track parameter a playing song sets from its slots (the editor and the pages leave it alone meanwhile) */
static int chain_owns(uint32_t id) { return (id >= P_SLEN && id <= P_SGATE) || id == P_SQNT; }
static const step_t *seq_steps(const track_t *t)
{
    uint32_t k = (uint32_t)(t - trk), live, s;
    if (!chain.running)
        return t->step;
    live = project_live_part(k);
    if (live >= NPART_LIVE)
        return chain_silent;
    s = chain.lane[live];
    return s < 4u ? chain.source[s].step[k] : chain_silent;
}
static void motion_restore(track_t *t);
/* a section starts (chain_start, chain_tick: once a section, not per block; not inlined: off the audio ISR's loop) */
static __attribute__((noinline)) void chain_apply(void)
{
    uint32_t i;
    const chain_live_row_t *r = &chain.config.row[chain.row];
    chain_row_t clock_row;
    live_chain_row_to_project(r, &clock_row);
    chain.clk = (uint8_t)chain_clock(&clock_row);
    for (i = 0; i < NTRK; i++) {
        track_t *t = &trk[i];
        uint32_t live = project_live_part(i), s = live < NPART_LIVE ? r->slot[live] : CHAIN_SILENT;
        seq_release(t);
        motion_restore(t);
        if (live < NPART_LIVE)
            chain.lane[live] = (uint8_t)(s < 4u ? s : CHAIN_SILENT);
        if (s < 4u) {
            memcpy(&t->p[P_SLEN], chain.source[s].timing[i], sizeof chain.timing[i]);
            t->p[P_SQNT] = chain.source[s].qnt[i];
        } else {
            t->p[P_SLEN] = CHAIN_SIL_LEN;
            t->p[P_SDIV] = CHAIN_SIL_DIV;
            t->p[P_SSWING] = 0;
            t->p[P_SQNT] = 1;
        }
        t->seq_idx = (uint16_t)(t->p[P_SLEN] - 1);
        t->seq_pos = 0x7FFFFFFFu;
        t->rh_n = t->rskip_n = 0;
        /* The old lane's delayed plays (NUDGE / TIME late, an early one latched or fired) end with it: only the clock
         * track is at a step boundary here, and a late one would see the sentinel as past its time and play the new
         * lane's last step before its first. (A note already sounding was released above.) */
        t->nd_late = t->nd_early = ND_NONE;
        t->nd_fired = 0;
    }
}
static void chain_start(void)
{
    uint32_t i;
    if (!chain.armed)
        return;
    chain.rec = song.rec;
    song.rec = 0;
    for (i = 0; i < NTRK; i++) {
        memcpy(chain.timing[i], &trk[i].p[P_SLEN], sizeof chain.timing[i]);
        chain.qnt[i] = (uint8_t)trk[i].p[P_SQNT];
    }
    chain.row = 0;
    chain.remaining = chain.config.row[0].repeat;
    chain.carry = 0;
    chain.running = 1;
    chain.armed = 0;
    chain_apply();
}
static void chain_stop(void)
{
    uint32_t i;
    chain.armed = 0;
    if (!chain.running)
        return;
    for (i = 0; i < NTRK; i++) {
        memcpy(&trk[i].p[P_SLEN], chain.timing[i], sizeof chain.timing[i]);
        trk[i].p[P_SQNT] = chain.qnt[i];
    }
    song.rec = chain.rec;
    chain.running = 0;
}
/* External-clock chain transitions retain the legacy grid-domain hand-off.
 * Internal-clock transitions are split around the exact boundary by
 * chain_tick_internal() and the caller in events_block(). */
static void chain_tick(uint32_t n)
{
    const track_t *t = &trk[chain.clk];
    uint32_t length;
    if (!chain.running || t->seq_pos >= 0x7FFFFFFFu ||
        t->seq_idx + 1u != (uint32_t)t->p[P_SLEN])
        return;
    length = step_samples(t, div_samples((uint32_t)t->p[P_SDIV]), t->seq_idx);
    if (t->seq_pos + n < length)
        return;
    if (chain.remaining > 1u) {
        chain.remaining--;
        return;
    }
    if (chain.row + 1u >= chain.config.count) {
        seq_stop();
        return;
    }
    chain.carry = t->seq_pos + n - length;
    chain.row++;
    chain.remaining = chain.config.row[chain.row].repeat;
    chain_apply();
}

/* Internal-clock chain boundary planner. action: 0 none, 1 apply next row,
 * 2 stop after the old row's prefix. The caller advances every track through
 * the prefix first, then applies the row and advances the carried suffix. */
static uint32_t chain_tick_internal(uint32_t n, uint8_t *action)
{
    const track_t *t = &trk[chain.clk];
    uint32_t length, carry;
    if (action)
        *action = 0u;
    if (!action || !chain.running || t->seq_pos >= 0x7FFFFFFFu ||
        t->seq_idx + 1u != (uint32_t)t->p[P_SLEN])
        return 0u;
    length = step_samples(t, div_samples((uint32_t)t->p[P_SDIV]), t->seq_idx);
    /* seq_tick_internal defers a boundary reached exactly at the previous
     * block end. chain_tick_internal already counted it in that prior block;
     * let seq_tick_internal consume it now without counting the loop twice. */
    if (t->seq_pos >= length || t->seq_pos + n < length)
        return 0u;
    carry = t->seq_pos + n - length;
    if (chain.remaining > 1u) {
        chain.remaining--;
        return 0u;
    }
    if (chain.row + 1u >= chain.config.count) {
        *action = 2u;
        return carry;
    }
    chain.carry = carry;
    chain.row++;
    chain.remaining = chain.config.row[chain.row].repeat;
    *action = 1u;
    return carry;
}
