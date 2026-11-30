/* SPDX-License-Identifier: GPL-3.0-only
 * Bounded fixed-memory Rings -> Clouds -> master scheduling primitive.
 * No DSP callback, live audio routing, allocation or ISR integration is implied.
 */
#ifndef RIC_RINGS_CLOUDS_PIPELINE_H
#define RIC_RINGS_CLOUDS_PIPELINE_H
#include <stdint.h>
#include "rings_clouds_resampler.h"

#define RIC_CLOUDS_BLOCK_FRAMES 32u
#define RIC_RINGS_DSP_MAX_BLOCK_FRAMES 24u
#define RIC_RINGS_HALF_FRAMES 128u
#define RIC_CLOUDS_INPUT_FIFO_CAPACITY 128u
#define RIC_CLOUDS_OUTPUT_FIFO_CAPACITY 256u
#define RIC_CLOUDS_PIPELINE_PRIME_FRAMES 64u

enum {
    RIC_CLOUDS_PIPELINE_INPUT_OVERFLOW = 1u,
    RIC_CLOUDS_PIPELINE_OUTPUT_OVERFLOW = 2u,
    RIC_CLOUDS_PIPELINE_OUTPUT_UNDERFLOW = 4u
};

typedef struct {
    ric_clouds_resampler_t downsampler;
    ric_clouds_resampler_t upsampler;
    ric_clouds_stereo_frame_t input_fifo[RIC_CLOUDS_INPUT_FIFO_CAPACITY];
    ric_clouds_stereo_frame_t output_fifo[RIC_CLOUDS_OUTPUT_FIFO_CAPACITY];
    uint16_t input_read, input_write, input_count;
    uint16_t output_read, output_write, output_count;
    uint16_t input_high_water, output_high_water;
    uint32_t faults;
} ric_clouds_pipeline_t;

static inline void ric_clouds_pipeline_init(ric_clouds_pipeline_t *p)
{
    if (!p) return;
    ric_clouds_resampler_reset(&p->downsampler);
    ric_clouds_resampler_reset(&p->upsampler);
    p->input_read = p->input_write = p->input_count = 0u;
    p->output_read = p->output_write = p->output_count = 0u;
    p->input_high_water = p->output_high_water = 0u;
    p->faults = 0u;
    /* A bounded 64-frame zero pre-roll covers the first two-block half. */
    for (uint32_t i = 0; i < RIC_CLOUDS_PIPELINE_PRIME_FRAMES; ++i) {
        p->output_fifo[p->output_write].left = 0;
        p->output_fifo[p->output_write].right = 0;
        p->output_write = (uint16_t)((p->output_write + 1u) & (RIC_CLOUDS_OUTPUT_FIFO_CAPACITY - 1u));
        ++p->output_count;
    }
    p->output_high_water = p->output_count;
}

static inline int ric_clouds_pipeline_push_rings_frame(
    ric_clouds_pipeline_t *p, int16_t left, int16_t right)
{
    ric_clouds_stereo_frame_t converted[2];
    if (!p || p->faults) return -1;
    uint32_t n = ric_clouds_downsample_step(&p->downsampler, left, right, converted);
    if (n > 1u || p->input_count + n > RIC_CLOUDS_INPUT_FIFO_CAPACITY) {
        p->faults |= RIC_CLOUDS_PIPELINE_INPUT_OVERFLOW;
        return -1;
    }
    if (n) {
        p->input_fifo[p->input_write] = converted[0];
        p->input_write = (uint16_t)((p->input_write + 1u) & (RIC_CLOUDS_INPUT_FIFO_CAPACITY - 1u));
        ++p->input_count;
        if (p->input_count > p->input_high_water) p->input_high_water = p->input_count;
    }
    return (int)n;
}

/* Accept one bounded Rings DSP chunk (the pinned Rings maximum is 24 frames). */
static inline int ric_clouds_pipeline_push_rings_block(
    ric_clouds_pipeline_t *p, const ric_clouds_stereo_frame_t *block, uint32_t frames)
{
    if (!p || !block || frames == 0u || frames > RIC_RINGS_DSP_MAX_BLOCK_FRAMES || p->faults)
        return -1;
    for (uint32_t i = 0; i < frames; ++i)
        if (ric_clouds_pipeline_push_rings_frame(p, block[i].left, block[i].right) < 0)
            return -1;
    return 0;
}

static inline int ric_clouds_pipeline_pop_clouds_block(
    ric_clouds_pipeline_t *p, ric_clouds_stereo_frame_t block[RIC_CLOUDS_BLOCK_FRAMES])
{
    if (!p || !block || p->faults || p->input_count < RIC_CLOUDS_BLOCK_FRAMES) return -1;
    for (uint32_t i = 0; i < RIC_CLOUDS_BLOCK_FRAMES; ++i) {
        block[i] = p->input_fifo[p->input_read];
        p->input_read = (uint16_t)((p->input_read + 1u) & (RIC_CLOUDS_INPUT_FIFO_CAPACITY - 1u));
    }
    p->input_count -= RIC_CLOUDS_BLOCK_FRAMES;
    return 0;
}

static inline int ric_clouds_pipeline_push_clouds_block(
    ric_clouds_pipeline_t *p, const ric_clouds_stereo_frame_t block[RIC_CLOUDS_BLOCK_FRAMES])
{
    if (!p || !block || p->faults) return -1;
    for (uint32_t i = 0; i < RIC_CLOUDS_BLOCK_FRAMES; ++i) {
        ric_clouds_stereo_frame_t converted[2];
        uint32_t n = ric_clouds_upsample_step(&p->upsampler, block[i].left, block[i].right, converted);
        if (n > 2u || p->output_count + n > RIC_CLOUDS_OUTPUT_FIFO_CAPACITY) {
            p->faults |= RIC_CLOUDS_PIPELINE_OUTPUT_OVERFLOW;
            return -1;
        }
        for (uint32_t j = 0; j < n; ++j) {
            p->output_fifo[p->output_write] = converted[j];
            p->output_write = (uint16_t)((p->output_write + 1u) & (RIC_CLOUDS_OUTPUT_FIFO_CAPACITY - 1u));
            ++p->output_count;
        }
        if (p->output_count > p->output_high_water) p->output_high_water = p->output_count;
    }
    return 0;
}

static inline int ric_clouds_pipeline_pop_master_half(
    ric_clouds_pipeline_t *p, ric_clouds_stereo_frame_t half[RIC_RINGS_HALF_FRAMES])
{
    if (!p || !half || p->faults) return -1;
    if (p->output_count < RIC_RINGS_HALF_FRAMES) {
        p->faults |= RIC_CLOUDS_PIPELINE_OUTPUT_UNDERFLOW;
        return -1;
    }
    for (uint32_t i = 0; i < RIC_RINGS_HALF_FRAMES; ++i) {
        half[i] = p->output_fifo[p->output_read];
        p->output_read = (uint16_t)((p->output_read + 1u) & (RIC_CLOUDS_OUTPUT_FIFO_CAPACITY - 1u));
    }
    p->output_count -= RIC_RINGS_HALF_FRAMES;
    return 0;
}
#endif
