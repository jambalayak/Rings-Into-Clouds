/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <string.h>
#include "../firmware/src/native_chain_runtime_adapter.h"

typedef struct { uint8_t reject_id, drop_id; } motion_policy_t;
static int check_motion(uint8_t owner, uint8_t param, int8_t value, void *context)
{
    motion_policy_t *policy = (motion_policy_t *)context;
    uint8_t id = (uint8_t)(param & RIC_MOTION_ID_MASK);
    assert(owner == PROJ_TRACK_RINGS || owner == PROJ_TRACK_DRUMS);
    if (id == policy->reject_id || value < -64)
        return -1;
    if (id == policy->drop_id)
        return 0;
    return 1;
}

int main(void)
{
    ric_project_bundle_state_t bundle;
    ric_native_chain_source_t source, staged[4];
    ric_song_chain_state_t song;
    chain_live_row_t rows[RIC_SONG_CHAIN_ROWS], old_rows[RIC_SONG_CHAIN_ROWS];
    uint8_t runtime_count = 0u, old_count;
    motion_store_t motion, old_motion;
    ric_native_chain_source_t source_before;
    step_t rings[NSTEP], drums[NSTEP], old_rings[NSTEP];
    int16_t rt[4], dt[4];
    uint8_t rq = 0xffu, dq = 0xffu;
    motion_policy_t policy = {99u, 6u};
    unsigned i;

    (void)trk; /* core.h owns a static runtime fixture in this host translation unit */
    memset(&bundle, 0, sizeof bundle);
    bundle.sequence.rings = (ric_sequence_timing_t){16, 2, 12, 64, 1, 0};
    bundle.sequence.drums = (ric_sequence_timing_t){32, 3, 25, 96, 0, 0};
    for (i = 0; i < NSTEP; ++i) {
        bundle.sequence.rings_step[i].note[0] = (uint8_t)(48u + i % 24u);
        bundle.sequence.rings_step[i].n = 1u;
        bundle.sequence.rings_step[i].velocity = 91u;
        bundle.sequence.rings_step[i].flags = (uint8_t)(i & 7u);
        bundle.sequence.rings_step[i].probability = (uint8_t)(i % 113u);
        bundle.drums.step[i].note[0] = (uint8_t)(36u + i % 8u);
        bundle.drums.step[i].n = 1u;
        bundle.drums.step[i].hit = (uint8_t)(1u << (i % 8u));
        bundle.drums.step[i].accent = (uint8_t)(i % 2u ? 1u << (i % 8u) : 0u);
        bundle.drums.step[i].velocity = 100u;
        bundle.drums.step[i].probability = 100u;
    }
    bundle.motion.count = 3u;
    bundle.motion.on = 3u;
    bundle.motion.event[0] = (ric_motion_event_t){7u, (uint8_t)(RIC_MOTION_LOCK | 5u), -12};
    bundle.motion.event[1] = (ric_motion_event_t){69u, 6u, 42}; /* valid but policy-inapplicable */
    bundle.motion.event[2] = (ric_motion_event_t){70u, 7u, 64};

    assert(ric_native_chain_source_extract(&bundle, &source));
    memset(rings, 0xa5, sizeof rings);
    memset(drums, 0x5a, sizeof drums);
    assert(ric_native_chain_source_preflight(&source, check_motion, &policy));
    assert(source.motion.count == 2u && source.motion.on == 9u);
    assert(source.motion.event[0].place == 7u);
    assert(source.motion.event[0].param == (uint8_t)(RIC_MOTION_LOCK | 5u));
    assert(source.motion.event[0].value == -12);
    assert(source.motion.event[1].place == 198u && source.motion.event[1].param == 7u);
    assert(source.motion.event[1].value == 64);
    ric_native_chain_motion_convert(&source, &motion);
    assert(motion.count == 2u && motion.on == 9u);
    assert(motion.event[0].param == (uint8_t)(RIC_MOTION_LOCK | 5u));
    assert(motion.event[0].value == -12 && motion.event[1].value == 64);

    ric_native_chain_source_convert(&source, rings, drums, rt, dt, &rq, &dq);
    assert(rings[63].note[0] == source.rings_step[63].note[0]);
    assert(rings[63].vel == 91u && rings[63].acc == 0u && rings[63].hit == 0u);
    assert(drums[63].hit == source.drums_step[63].hit);
    assert(drums[63].acc == source.drums_step[63].accent);
    assert(drums[63].vel == 100u);
    assert(rt[0] == 16 && rt[1] == 2 && rt[2] == 12 && rt[3] == 64);
    assert(dt[0] == 32 && dt[1] == 3 && dt[2] == 25 && dt[3] == 96);
    assert(rq == 1u && dq == 0u);

    old_motion = motion;
    memcpy(old_rings, rings, sizeof rings);
    source_before = source;
    source.timing[1].division = 10; /* no clamping: reject before destination mutation */
    source_before.timing[1].division = 10;
    assert(!ric_native_chain_source_preflight(&source, check_motion, &policy));
    assert(!memcmp(&source_before, &source, sizeof source));
    assert(!memcmp(&old_motion, &motion, sizeof motion));
    assert(!memcmp(old_rings, rings, sizeof rings));

    source.timing[1].division = 3;
    policy.reject_id = 7u;
    source_before = source;
    assert(!ric_native_chain_source_preflight(&source, check_motion, &policy));
    assert(!memcmp(&source_before, &source, sizeof source));
    assert(!memcmp(&old_motion, &motion, sizeof motion));

    /* All distinct referenced slots must be loaded and preflighted before
     * runtime arrangement output is touched. */
    policy.reject_id = 98u;
    memset(&song, 0, sizeof song);
    song.count = 2u;
    song.row[0] = (ric_song_chain_row_t){0u, 3u, 2u};
    song.row[1] = (ric_song_chain_row_t){RIC_SONG_CHAIN_SILENT, 0u, 1u};
    staged[0] = source;
    staged[3] = source;
    assert(!ric_native_chain_sources_preflight(&song, staged, 1u, check_motion, &policy));
    assert(ric_native_chain_sources_preflight(&song, staged, 9u, check_motion, &policy));
    memset(rows, 0x5a, sizeof rows);
    assert(ric_native_chain_song_to_runtime(&song, &runtime_count, rows));
    assert(runtime_count == 2u);
    assert(rows[0].slot[0] == 0u && rows[0].slot[1] == 3u && rows[0].repeat == 2u);
    assert(rows[1].slot[0] == RIC_SONG_CHAIN_SILENT && rows[1].slot[1] == 0u);
    assert(rows[2].slot[0] == RIC_SONG_CHAIN_SILENT && rows[2].repeat == 1u);

    memcpy(old_rows, rows, sizeof rows);
    old_count = runtime_count;
    song.row[1].repeat = 0u;
    assert(!ric_native_chain_song_to_runtime(&song, &runtime_count, rows));
    assert(runtime_count == old_count && !memcmp(old_rows, rows, sizeof rows));
    song.row[1].repeat = 1u;
    staged[3].timing[0].swing = 101;
    assert(!ric_native_chain_sources_preflight(&song, staged, 9u, check_motion, &policy));
    assert(staged[0].timing[0].swing == 12);
    return 0;
}
