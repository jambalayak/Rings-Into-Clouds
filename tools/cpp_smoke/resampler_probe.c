/* SPDX-License-Identifier: GPL-3.0-only
 * Target compile probe for the fixed-point Rings/Clouds FIR and bounded FIFOs.
 * Compiled, not executed: no peripheral access or live audio routing.
 */
#include <stdint.h>
#include "rings_clouds_pipeline.h"

static ric_clouds_pipeline_t pipeline;
static ric_clouds_stereo_frame_t rings_chunk[RIC_RINGS_DSP_MAX_BLOCK_FRAMES];
static ric_clouds_stereo_frame_t clouds_block[RIC_CLOUDS_BLOCK_FRAMES];
static ric_clouds_stereo_frame_t master_half[RIC_RINGS_HALF_FRAMES];

int32_t ric_clouds_resampler_target_probe(int16_t seed)
{
    ric_clouds_stereo_frame_t converted[2];
    int32_t checksum = 0;
    ric_clouds_resampler_reset(&pipeline.downsampler);
    ric_clouds_resampler_reset(&pipeline.upsampler);
    for (uint32_t i = 0; i < RIC_CLOUDS_DOWN_M; ++i) {
        int16_t left = (int16_t)(seed + (int16_t)(i * 13u));
        int16_t right = (int16_t)(-seed - (int16_t)(i * 7u));
        uint32_t count = ric_clouds_downsample_step(
            &pipeline.downsampler, left, right, converted);
        checksum += (int32_t)count;
        if (count) checksum += converted[0].left;
    }
    for (uint32_t i = 0; i < RIC_CLOUDS_UP_M; ++i) {
        int16_t left = (int16_t)(seed + (int16_t)(i * 11u));
        int16_t right = (int16_t)(-seed - (int16_t)(i * 5u));
        uint32_t count = ric_clouds_upsample_step(
            &pipeline.upsampler, left, right, converted);
        checksum += (int32_t)count;
        if (count) checksum += converted[count - 1u].right;
    }

    ric_clouds_pipeline_init(&pipeline);
    for (uint32_t i = 0; i < RIC_RINGS_DSP_MAX_BLOCK_FRAMES; ++i) {
        rings_chunk[i].left = (int16_t)(seed + (int16_t)i);
        rings_chunk[i].right = (int16_t)(-seed - (int16_t)i);
    }
    for (uint32_t i = 0; i < RIC_CLOUDS_BLOCK_FRAMES; ++i) {
        clouds_block[i].left = (int16_t)(seed + (int16_t)i);
        clouds_block[i].right = (int16_t)(-seed - (int16_t)i);
    }
    if (ric_clouds_pipeline_push_rings_block(
            &pipeline, rings_chunk, RIC_RINGS_DSP_MAX_BLOCK_FRAMES) != 0)
        return -1;
    (void)ric_clouds_pipeline_pop_clouds_block(&pipeline, clouds_block);
    (void)ric_clouds_pipeline_push_clouds_block(&pipeline, clouds_block);
    (void)ric_clouds_pipeline_pop_master_half(&pipeline, master_half);
    return checksum + (int32_t)pipeline.faults +
           (int32_t)pipeline.downsampler.phase + (int32_t)pipeline.upsampler.phase;
}
