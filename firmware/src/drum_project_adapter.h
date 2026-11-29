/* SPDX-License-Identifier: GPL-3.0-only
 * Field-wise bridge between the existing DRUM track storage and the native
 * eight-lane project section. This does not select an engine or persist voices.
 */
#ifndef RIC_DRUM_PROJECT_ADAPTER_H
#define RIC_DRUM_PROJECT_ADAPTER_H

#include <stdint.h>
#include "core.h"
#include "drum_project_codec.h"

/* Capture only persistent DRUM controls, lane levels and the 64-step grid.
 * Runtime drum voices, lane owners, metal sources, mute state and envelopes
 * are deliberately excluded. The caller supplies the track's parameter and
 * step arrays; capture rejects values outside the native schema. */
static inline int ric_drum_project_capture_track(
    const int16_t params[P_COUNT],
    const step_t steps[NSTEP],
    ric_drum_project_state_t *out)
{
    ric_drum_project_state_t staged;
    uint32_t i;
    if (!params || !steps || !out)
        return 0;

    for (i = 0; i < 8u; ++i) {
        int16_t v = params[P_E0 + i];
        if (v < 0 || v > 127)
            return 0;
        staged.engine_params[i] = (uint8_t)v;
    }
    for (i = 0; i < RIC_DRUM_LANE_COUNT; ++i) {
        int16_t v = params[P_LN0 + i];
        if (v < 0 || v > 127)
            return 0;
        staged.lane_level[i] = (uint8_t)v;
    }
    for (i = 0; i < NSTEP; ++i) {
        uint32_t j;
        for (j = 0; j < 4u; ++j)
            staged.step[i].note[j] = steps[i].note[j];
        staged.step[i].n = steps[i].n;
        staged.step[i].time = steps[i].time;
        staged.step[i].flags = steps[i].flags;
        staged.step[i].velocity = steps[i].vel;
        staged.step[i].hit = steps[i].hit;
        staged.step[i].accent = steps[i].acc;
        staged.step[i].probability = steps[i].probability;
    }
    if (!ric_drum_project_valid(&staged))
        return 0;
    *out = staged;
    return 1;
}

/* Apply after the project bundle has been fully decoded and validated.
 * The caller MUST hold the same audio-IRQ exclusion used by project restore:
 * this routine updates parameter and step arrays, not a live audio snapshot.
 * No transient voice or lane-memory state is restored. */
static inline int ric_drum_project_apply_track(
    const ric_drum_project_state_t *state,
    int16_t params[P_COUNT],
    step_t steps[NSTEP])
{
    uint32_t i;
    if (!params || !steps || !ric_drum_project_valid(state))
        return 0;

    for (i = 0; i < 8u; ++i)
        params[P_E0 + i] = state->engine_params[i];
    for (i = 0; i < RIC_DRUM_LANE_COUNT; ++i)
        params[P_LN0 + i] = state->lane_level[i];
    for (i = 0; i < NSTEP; ++i) {
        uint32_t j;
        for (j = 0; j < 4u; ++j)
            steps[i].note[j] = state->step[i].note[j];
        steps[i].n = state->step[i].n;
        steps[i].time = state->step[i].time;
        steps[i].flags = state->step[i].flags;
        steps[i].vel = state->step[i].velocity;
        steps[i].hit = state->step[i].hit;
        steps[i].acc = state->step[i].accent;
        steps[i].probability = state->step[i].probability;
    }
    return 1;
}

#endif
