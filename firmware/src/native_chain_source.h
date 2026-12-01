/* SPDX-License-Identifier: GPL-3.0-only
 * Extract only song-playback performance data from one validated native slot.
 * Sound patches and module/global settings deliberately remain untouched.
 */
#ifndef RIC_NATIVE_CHAIN_SOURCE_H
#define RIC_NATIVE_CHAIN_SOURCE_H
#include <stdint.h>
#include <string.h>
#include "project_bundle.h"

typedef struct {
    uint8_t note[4], n, time, flags, velocity, hit, accent, probability;
} ric_native_chain_drum_step_t;

typedef struct {
    ric_sequence_step_t rings_step[RIC_SEQUENCE_STEP_COUNT];
    ric_native_chain_drum_step_t drums_step[RIC_DRUM_STEP_COUNT];
    ric_sequence_timing_t timing[2]; /* live part 0 Rings, live part 1 Drums */
    ric_motion_project_state_t motion; /* places and enable mask use runtime tracks 0 / 3 */
} ric_native_chain_source_t;

/* The bundle must already have passed ric_project_bundle_decode(). */
static inline int ric_native_chain_source_extract(const ric_project_bundle_state_t *bundle,
                                                   ric_native_chain_source_t *out)
{
    ric_native_chain_source_t staged;
    unsigned i, j;
    if (!bundle || !out ||
        !ric_sequence_project_valid(&bundle->sequence) ||
        !ric_drum_project_valid(&bundle->drums) ||
        !ric_motion_project_valid(&bundle->motion))
        return 0;

    memset(&staged, 0, sizeof staged);
    memcpy(staged.rings_step, bundle->sequence.rings_step,
           sizeof staged.rings_step);
    for (i = 0; i < RIC_DRUM_STEP_COUNT; ++i) {
        ric_native_chain_drum_step_t *dst = &staged.drums_step[i];
        for (j = 0; j < 4u; ++j) dst->note[j] = bundle->drums.step[i].note[j];
        dst->n = bundle->drums.step[i].n;
        dst->time = bundle->drums.step[i].time;
        dst->flags = bundle->drums.step[i].flags;
        dst->velocity = bundle->drums.step[i].velocity;
        dst->hit = bundle->drums.step[i].hit;
        dst->accent = bundle->drums.step[i].accent;
        dst->probability = bundle->drums.step[i].probability;
    }
    staged.timing[0] = bundle->sequence.rings;
    staged.timing[1] = bundle->sequence.drums;

    staged.motion.count = bundle->motion.count;
    /* Native enable bits are compact (bit 0 Rings, bit 1 Drums); the frozen
     * runtime motion_store_t indexes the four project tracks (0 and 3). */
    staged.motion.on = (uint8_t)((bundle->motion.on & 1u) |
                                 ((bundle->motion.on & 2u) << 2));
    for (i = 0; i < bundle->motion.count; ++i) {
        const ric_motion_event_t *src = &bundle->motion.event[i];
        ric_motion_event_t *dst = &staged.motion.event[i];
        unsigned live_part = src->place >> 6;
        unsigned step = src->place & 0x3fu;
        dst->place = (uint8_t)(((live_part == 0u ? 0u : 3u) << 6) | step);
        dst->param = src->param;
        dst->value = src->value;
    }
    *out = staged;
    return 1;
}
#endif
