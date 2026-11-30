/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: Global project/runtime boundary adapter.
 *
 * Maps the active song globals and current project name to the fixed-width
 * native Global section. Call apply while the audio IRQ is excluded, as part
 * of the same stopped-transport restore transaction as Rings and Drums.
 */
#ifndef RIC_GLOBAL_PROJECT_ADAPTER_H
#define RIC_GLOBAL_PROJECT_ADAPTER_H
#include <stdint.h>
#include <string.h>
#include "global_project_codec.h"

/* name points to the runtime's 13-byte, NUL-terminated project name.
 * Values are the live song.g[] fields (not UI page IDs or legacy placeholders).
 * The output is untouched on failure. */
static inline int ric_global_project_capture(
    ric_global_project_state_t *out,
    const char *name,
    int16_t bpm, int16_t swing, int16_t clock, int16_t tune, int16_t midi_route,
    int16_t rings_channel, int16_t drums_channel)
{
    ric_global_project_state_t staged;
    unsigned i;
    if (!out || !name || bpm < 0 || bpm > 240 || swing < 0 || swing > 100 ||
        clock < 0 || clock > 2 || tune < -50 || tune > 50 ||
        midi_route < 0 || midi_route > 5 || rings_channel < 0 || rings_channel > 17 ||
        drums_channel < 0 || drums_channel > 17)
        return 0;
    for (i = 0; i < RIC_GLOBAL_PROJECT_NAME_SIZE; ++i) {
        uint8_t c = (uint8_t)name[i];
        if (!c) {
            memset(staged.name + i, 0, RIC_GLOBAL_PROJECT_NAME_SIZE - i);
            break;
        }
        staged.name[i] = c;
    }
    staged.bpm = (uint16_t)bpm;
    staged.swing = (uint8_t)swing;
    staged.clock = (uint8_t)clock;
    staged.tune = tune;
    staged.midi_route = (uint8_t)midi_route;
    staged.track_channel[0] = (uint8_t)rings_channel;
    staged.track_channel[1] = (uint8_t)drums_channel;
    staged.reserved = 0u;
    if (!ric_global_project_valid(&staged))
        return 0;
    *out = staged;
    return 1;
}

/* All destinations are required. Validation completes before any output is
 * written, so an invalid section cannot partially update runtime globals. */
static inline int ric_global_project_apply(
    const ric_global_project_state_t *state,
    char name[RIC_GLOBAL_PROJECT_NAME_SIZE + 1u],
    int16_t *bpm, int16_t *swing, int16_t *clock, int16_t *tune, int16_t *midi_route,
    int16_t *rings_channel, int16_t *drums_channel)
{
    char staged_name[RIC_GLOBAL_PROJECT_NAME_SIZE + 1u];
    unsigned i;
    if (!name || !bpm || !swing || !clock || !tune || !midi_route || !rings_channel || !drums_channel ||
        !ric_global_project_valid(state))
        return 0;
    for (i = 0; i < RIC_GLOBAL_PROJECT_NAME_SIZE; ++i)
        staged_name[i] = (char)state->name[i];
    staged_name[RIC_GLOBAL_PROJECT_NAME_SIZE] = '\0';
    memcpy(name, staged_name, sizeof staged_name);
    *bpm = (int16_t)state->bpm;
    *swing = (int16_t)state->swing;
    *clock = (int16_t)state->clock;
    *tune = state->tune;
    *midi_route = (int16_t)state->midi_route;
    *rings_channel = (int16_t)state->track_channel[0];
    *drums_channel = (int16_t)state->track_channel[1];
    return 1;
}
#endif
