/* SPDX-License-Identifier: GPL-3.0-only
 * Fixed-point stereo polyphase conversion between FM-1 and Clouds rates.
 * DSP primitive only; this is not connected to the audio ISR.
 */
#ifndef RIC_RINGS_CLOUDS_RESAMPLER_H
#define RIC_RINGS_CLOUDS_RESAMPLER_H
#include <stdint.h>
#include "rings_clouds_fir.h"

#if (RIC_CLOUDS_FIR_TAPS == 0u) || ((RIC_CLOUDS_FIR_TAPS & (RIC_CLOUDS_FIR_TAPS - 1u)) != 0u)
#error "RIC_CLOUDS_FIR_TAPS must be a non-zero power of two"
#endif

typedef struct {
    int16_t history[RIC_CLOUDS_FIR_TAPS][2];
    uint16_t write_index;
    uint16_t phase;
} ric_clouds_resampler_t;

typedef struct { int16_t left, right; } ric_clouds_stereo_frame_t;

static inline void ric_clouds_resampler_reset(ric_clouds_resampler_t *state)
{
    if (!state) return;
    for (uint32_t i = 0; i < RIC_CLOUDS_FIR_TAPS; ++i) {
        state->history[i][0] = 0;
        state->history[i][1] = 0;
    }
    state->write_index = 0u;
    state->phase = 0u;
}

static inline int16_t ric_clouds_resampler_saturate_q15(int64_t accumulator)
{
    int64_t rounded = accumulator >= 0
        ? (accumulator + (1ll << (RIC_CLOUDS_FIR_Q - 1))) >> RIC_CLOUDS_FIR_Q
        : -(((-accumulator) + (1ll << (RIC_CLOUDS_FIR_Q - 1))) >> RIC_CLOUDS_FIR_Q);
    if (rounded > 32767) rounded = 32767;
    if (rounded < -32768) rounded = -32768;
    return (int16_t)rounded;
}

static inline int16_t ric_clouds_resampler_convolve(
    const ric_clouds_resampler_t *state, uint16_t newest,
    const int16_t coefficients[RIC_CLOUDS_FIR_TAPS], int reverse, uint32_t channel)
{
    int64_t accumulator = 0;
    /* Walk the power-of-two history ring linearly. Avoid a division/modulo
     * in the innermost FIR loop; reverse the coefficient pointer for the
     * mirrored polyphase rows without changing sample chronology. */
    uint32_t index = ((uint32_t)newest + 1u) & (RIC_CLOUDS_FIR_TAPS - 1u);
    if (reverse) {
        for (uint32_t tap = 0; tap < RIC_CLOUDS_FIR_TAPS; ++tap) {
            accumulator += (int32_t)state->history[index][channel] *
                           coefficients[RIC_CLOUDS_FIR_TAPS - 1u - tap];
            index = (index + 1u) & (RIC_CLOUDS_FIR_TAPS - 1u);
        }
    } else {
        for (uint32_t tap = 0; tap < RIC_CLOUDS_FIR_TAPS; ++tap) {
            accumulator += (int32_t)state->history[index][channel] * coefficients[tap];
            index = (index + 1u) & (RIC_CLOUDS_FIR_TAPS - 1u);
        }
    }
    return ric_clouds_resampler_saturate_q15(accumulator);
}

/* One input frame; returns 0..2 output frames in chronological order.
 * The up-converter may emit two frames for one source frame. */
static inline uint32_t ric_clouds_downsample_step(
    ric_clouds_resampler_t *state, int16_t left, int16_t right,
    ric_clouds_stereo_frame_t output[2])
{
    if (!state || !output || state->phase >= RIC_CLOUDS_DOWN_M) return 0u;
    state->history[state->write_index][0] = left;
    state->history[state->write_index][1] = right;
    uint16_t current = state->write_index;
    state->write_index = (uint16_t)((state->write_index + 1u) & (RIC_CLOUDS_FIR_TAPS - 1u));
    uint32_t phase = (uint32_t)state->phase + RIC_CLOUDS_DOWN_L;
    if (phase < RIC_CLOUDS_DOWN_M) {
        state->phase = (uint16_t)phase;
        return 0u;
    }
    phase -= RIC_CLOUDS_DOWN_M;
    state->phase = (uint16_t)phase;
    uint32_t polyphase = (RIC_CLOUDS_DOWN_L - phase) % RIC_CLOUDS_DOWN_L;
    uint32_t delay = phase != 0u;
    uint16_t newest = (uint16_t)((current - delay) & (RIC_CLOUDS_FIR_TAPS - 1u));
    uint32_t row = polyphase;
    int reverse = row >= RIC_CLOUDS_DOWN_PHASES;
    if (reverse) row = RIC_CLOUDS_DOWN_L - 1u - row;
    output[0].left = ric_clouds_resampler_convolve(
        state, newest, RIC_CLOUDS_DOWN_FIR[row], reverse, 0u);
    output[0].right = ric_clouds_resampler_convolve(
        state, newest, RIC_CLOUDS_DOWN_FIR[row], reverse, 1u);
    return 1u;
}

static inline uint32_t ric_clouds_upsample_step(
    ric_clouds_resampler_t *state, int16_t left, int16_t right,
    ric_clouds_stereo_frame_t output[2])
{
    if (!state || !output || state->phase >= RIC_CLOUDS_UP_M) return 0u;
    state->history[state->write_index][0] = left;
    state->history[state->write_index][1] = right;
    uint16_t current = state->write_index;
    state->write_index = (uint16_t)((state->write_index + 1u) % RIC_CLOUDS_FIR_TAPS);
    uint32_t phase = (uint32_t)state->phase + RIC_CLOUDS_UP_L;
    uint32_t produced = 0u;
    while (phase >= RIC_CLOUDS_UP_M) {
        phase -= RIC_CLOUDS_UP_M;
        uint32_t polyphase = (RIC_CLOUDS_UP_L - phase) % RIC_CLOUDS_UP_L;
        uint32_t delay = phase != 0u;
        uint16_t newest = (uint16_t)((current + RIC_CLOUDS_FIR_TAPS - delay) % RIC_CLOUDS_FIR_TAPS);
        uint32_t row = polyphase;
        int reverse = row >= RIC_CLOUDS_UP_PHASES;
        if (reverse) row = RIC_CLOUDS_UP_L - 1u - row;
        output[produced].left = ric_clouds_resampler_convolve(
            state, newest, RIC_CLOUDS_UP_FIR[row], reverse, 0u);
        output[produced].right = ric_clouds_resampler_convolve(
            state, newest, RIC_CLOUDS_UP_FIR[row], reverse, 1u);
        ++produced;
    }
    state->phase = (uint16_t)phase;
    return produced;
}
#endif
