/* SPDX-License-Identifier: GPL-3.0-only
 * Exact rational frame scheduler for the 44,117.647 -> 32,000 Hz Clouds feed.
 * This schedules sample instants only; it is not the audio interpolation filter.
 */
#ifndef RIC_RINGS_CLOUDS_RATE_H
#define RIC_RINGS_CLOUDS_RATE_H

#include <stdint.h>

#define RIC_CLOUDS_RATE_NUM 272u
#define RIC_CLOUDS_RATE_DEN 375u

typedef struct {
    uint16_t phase;
    uint32_t input_frames;
    uint32_t output_frames;
} ric_clouds_rate_clock_t;

static inline void ric_clouds_rate_clock_reset(ric_clouds_rate_clock_t *clock)
{
    if (!clock) return;
    clock->phase = 0u;
    clock->input_frames = 0u;
    clock->output_frames = 0u;
}

/* Advance by source frames and return the number of destination instants due.
 * Since NUM < DEN, each source frame schedules zero or one destination frame.
 * The caller still needs a band-limited polyphase FIR at the returned phases.
 */
static inline uint32_t ric_clouds_rate_clock_advance(
    ric_clouds_rate_clock_t *clock, uint32_t source_frames)
{
    uint32_t produced = 0u;
    if (!clock || clock->phase >= RIC_CLOUDS_RATE_DEN)
        return 0u;
    for (uint32_t i = 0u; i < source_frames; ++i) {
        uint32_t phase = (uint32_t)clock->phase + RIC_CLOUDS_RATE_NUM;
        if (phase >= RIC_CLOUDS_RATE_DEN) {
            phase -= RIC_CLOUDS_RATE_DEN;
            ++produced;
        }
        clock->phase = (uint16_t)phase;
    }
    clock->input_frames += source_frames;
    clock->output_frames += produced;
    return produced;
}

#endif
