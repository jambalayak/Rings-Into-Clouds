/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: complete native project/runtime boundary.
 *
 * This composes the independently tested module adapters. Capture uses a
 * caller-owned pool-backed scratch bundle to avoid a large firmware stack allocation.
 * Capture and apply both require stopped transport and audio-IRQ exclusion. Marbles transport
 * countdowns/event backlog are transient and must be reset by the caller.
 * This is not yet wired into the legacy project flash/save path.
 */
#ifndef RIC_PROJECT_RUNTIME_ADAPTER_H
#define RIC_PROJECT_RUNTIME_ADAPTER_H
#include <stdint.h>
#include "project_bundle.h"
#include "rings_project_adapter.h"
#include "clouds_project_adapter.h"
#include "drum_project_adapter.h"
#include "global_project_adapter.h"

static inline int ric_project_runtime_capture(
    ric_project_bundle_state_t *out,
    ric_project_bundle_state_t *scratch,
    const int16_t drum_params[P_COUNT],
    const step_t drum_steps[NSTEP],
    uint32_t drum_engine,
    const char *project_name,
    int16_t bpm, int16_t swing, int16_t clock, int16_t tune, int16_t midi_route,
    int16_t rings_channel, int16_t drums_channel,
    const marbles_control_t *marbles_control,
    const marbles_engine_t *marbles_engine)
{
    uint8_t marbles_wire[RIC_MARBLES_PROJECT_CODEC_SIZE];
    if (!out || !scratch || out == scratch || !drum_params || !drum_steps || drum_engine != ENGI_DRUM ||
        !marbles_control || !marbles_engine)
        return 0;
    if (!ric_rings_project_capture(&scratch->rings) ||
        !ric_marbles_project_encode(marbles_wire, sizeof marbles_wire,
                                    marbles_control, marbles_engine) ||
        !ric_marbles_project_decode(marbles_wire, sizeof marbles_wire,
                                    &scratch->marbles_control, &scratch->marbles_engine) ||
        !ric_clouds_project_capture(&scratch->clouds) ||
        !ric_drum_project_capture_track(drum_params, drum_steps, &scratch->drums) ||
        !ric_global_project_capture(&scratch->global, project_name, bpm, swing,
                                    clock, tune, midi_route, rings_channel, drums_channel))
        return 0;
    /* The firmware-facing capture adds the live chain arrangement after this
     * module-level capture. Host adapter callers get a deterministic empty chain. */
    scratch->song = (ric_song_chain_state_t){0};
    scratch->sequence = (ric_sequence_project_state_t){0};
    scratch->sequence.rings = (ric_sequence_timing_t){16,2,0,64,1,0};
    scratch->sequence.drums = (ric_sequence_timing_t){16,2,0,64,1,0};
    scratch->motion = (ric_motion_project_state_t){0};
    *out = *scratch;
    return 1;
}

/* All fields are validated before the first runtime destination is changed.
 * The caller excludes the audio IRQ and resets Marbles' transient scheduler
 * state as part of the same load transaction. */
static inline int ric_project_runtime_apply(
    const ric_project_bundle_state_t *state,
    int16_t drum_params[P_COUNT],
    step_t drum_steps[NSTEP],
    uint32_t drum_engine,
    char project_name[RIC_GLOBAL_PROJECT_NAME_SIZE + 1u],
    int16_t *bpm, int16_t *swing, int16_t *clock, int16_t *tune, int16_t *midi_route,
    int16_t *rings_channel, int16_t *drums_channel,
    marbles_control_t *marbles_control,
    marbles_engine_t *marbles_engine)
{
    uint8_t marbles_wire[RIC_MARBLES_PROJECT_CODEC_SIZE];
    if (!state || !drum_params || !drum_steps || drum_engine != ENGI_DRUM || !project_name ||
        !bpm || !swing || !clock || !tune || !midi_route ||
        !rings_channel || !drums_channel || !marbles_control || !marbles_engine)
        return 0;
    if (!ric_rings_project_valid(&state->rings) ||
        !ric_marbles_project_encode(marbles_wire, sizeof marbles_wire,
                                    &state->marbles_control, &state->marbles_engine) ||
        !ric_clouds_project_valid(&state->clouds) ||
        !ric_drum_project_valid(&state->drums) ||
        !ric_global_project_valid(&state->global) ||
        !ric_song_chain_valid(&state->song) || state->song.count != 0u ||
        !ric_sequence_project_valid(&state->sequence) ||
        !ric_motion_project_valid(&state->motion))
        return 0; /* Non-empty Song apply waits for source-slot validation/cache rebuild. */
    if (!ric_rings_project_apply(&state->rings) ||
        !ric_clouds_project_apply(&state->clouds) ||
        !ric_drum_project_apply_track(&state->drums, drum_params, drum_steps) ||
        !ric_global_project_apply(&state->global, project_name, bpm, swing, clock,
                                  tune, midi_route, rings_channel, drums_channel))
        return 0;
    *marbles_control = state->marbles_control;
    *marbles_engine = state->marbles_engine;
    return 1;
}
#endif
