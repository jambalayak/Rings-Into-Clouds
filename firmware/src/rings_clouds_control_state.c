/* SPDX-License-Identifier: GPL-3.0-only
 * Ordinary-firmware authoritative Rings/Clouds front-panel state.
 * UI and project transactions are main-loop writers. Sequence counters make
 * snapshots coherent for readers without tying this state to DSP construction.
 */
#include "rings_clouds_control_state.h"

static volatile uint32_t rings_seq;
static volatile ric_rings_project_state_t rings_state = {
    0.5f, 0.5f, 0.5f, 0.5f, 0u, 4u, 0u
};
static volatile uint32_t clouds_seq;
static volatile ric_clouds_project_state_t clouds_state = {
    {0.5f, 0.5f, 0.0f, 0.5f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f, 0u},
    0u, 0u, 0u
};

int ric_rings_control_state_get(ric_rings_project_state_t *out)
{
    ric_rings_project_state_t staged;
    uint32_t before, after;
    if (!out) return 0;
    before = __atomic_load_n(&rings_seq, __ATOMIC_ACQUIRE);
    if (before & 1u) return 0;
    staged.structure = rings_state.structure;
    staged.brightness = rings_state.brightness;
    staged.damping = rings_state.damping;
    staged.position = rings_state.position;
    staged.model = rings_state.model;
    staged.polyphony = rings_state.polyphony;
    staged.bypass = rings_state.bypass;
    after = __atomic_load_n(&rings_seq, __ATOMIC_ACQUIRE);
    if (before != after || (after & 1u) || !ric_rings_project_valid(&staged))
        return 0;
    *out = staged;
    return 1;
}

int ric_rings_control_state_set(const ric_rings_project_state_t *state)
{
    uint32_t seq;
    if (!ric_rings_project_valid(state)) return 0;
    seq = __atomic_load_n(&rings_seq, __ATOMIC_RELAXED);
    if (seq & 1u) ++seq;
    __atomic_store_n(&rings_seq, seq + 1u, __ATOMIC_RELEASE);
    rings_state.structure = state->structure;
    rings_state.brightness = state->brightness;
    rings_state.damping = state->damping;
    rings_state.position = state->position;
    rings_state.model = state->model;
    rings_state.polyphony = state->polyphony;
    rings_state.bypass = state->bypass;
    __atomic_store_n(&rings_seq, seq + 2u, __ATOMIC_RELEASE);
    return 1;
}

int ric_clouds_control_state_get(ric_clouds_project_state_t *out)
{
    ric_clouds_project_state_t staged;
    uint32_t before, after;
    if (!out) return 0;
    before = __atomic_load_n(&clouds_seq, __ATOMIC_ACQUIRE);
    if (before & 1u) return 0;
    staged.params.position = clouds_state.params.position;
    staged.params.size = clouds_state.params.size;
    staged.params.pitch = clouds_state.params.pitch;
    staged.params.density = clouds_state.params.density;
    staged.params.texture = clouds_state.params.texture;
    staged.params.dry_wet = clouds_state.params.dry_wet;
    staged.params.stereo_spread = clouds_state.params.stereo_spread;
    staged.params.feedback = clouds_state.params.feedback;
    staged.params.reverb = clouds_state.params.reverb;
    staged.params.freeze = clouds_state.params.freeze;
    staged.mode = clouds_state.mode;
    staged.bypass = clouds_state.bypass;
    staged.quality = clouds_state.quality;
    after = __atomic_load_n(&clouds_seq, __ATOMIC_ACQUIRE);
    if (before != after || (after & 1u) || !ric_clouds_project_valid(&staged))
        return 0;
    *out = staged;
    return 1;
}

int ric_clouds_control_state_set(const ric_clouds_project_state_t *state)
{
    uint32_t seq;
    if (!ric_clouds_project_valid(state)) return 0;
    seq = __atomic_load_n(&clouds_seq, __ATOMIC_RELAXED);
    if (seq & 1u) ++seq;
    __atomic_store_n(&clouds_seq, seq + 1u, __ATOMIC_RELEASE);
    clouds_state.params.position = state->params.position;
    clouds_state.params.size = state->params.size;
    clouds_state.params.pitch = state->params.pitch;
    clouds_state.params.density = state->params.density;
    clouds_state.params.texture = state->params.texture;
    clouds_state.params.dry_wet = state->params.dry_wet;
    clouds_state.params.stereo_spread = state->params.stereo_spread;
    clouds_state.params.feedback = state->params.feedback;
    clouds_state.params.reverb = state->params.reverb;
    clouds_state.params.freeze = state->params.freeze;
    clouds_state.mode = state->mode;
    clouds_state.bypass = state->bypass;
    clouds_state.quality = 0u;
    __atomic_store_n(&clouds_seq, seq + 2u, __ATOMIC_RELEASE);
    return 1;
}
