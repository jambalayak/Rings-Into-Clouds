/* SPDX-License-Identifier: GPL-3.0-only
 * No-extra-storage Q15 overlay used for master reverb in one FM-1 audio block.
 *
 * A 32-frame stereo FM-1 output block contains 64 int32_t Q15 samples (256 B).
 * The Q15 effect view occupies its upper 128 B. Pack runs backwards and expand
 * runs forwards so unread samples are never overwritten. This is a typed C
 * union view, not a pointer cast. audio.c stores actual overlay objects in abuf.
 */
#ifndef RIC_AUDIO_Q15_OVERLAY_H
#define RIC_AUDIO_Q15_OVERLAY_H

#include <stddef.h>
#include <stdint.h>
#include "rings_clouds_abi.h"

#define RIC_AUDIO_Q15_OVERLAY_FRAMES 32u
#define RIC_AUDIO_Q15_OVERLAY_SAMPLES (2u * RIC_AUDIO_Q15_OVERLAY_FRAMES)

typedef struct {
    int32_t prefix_words[RIC_AUDIO_Q15_OVERLAY_SAMPLES / 2u];
    ric_stereo_q15_buffer_t q15;
} ric_audio_q15_effect_view_t;

typedef union {
    int32_t mix_words[RIC_AUDIO_Q15_OVERLAY_SAMPLES];
    ric_audio_q15_effect_view_t effect_view;
} ric_audio_q15_overlay_t;

#if defined(__cplusplus)
static_assert(sizeof(ric_stereo_q15_buffer_t) ==
                  RIC_AUDIO_Q15_OVERLAY_SAMPLES * sizeof(int16_t),
              "Q15 overlay must contain exactly 32 stereo frames");
static_assert(offsetof(ric_audio_q15_effect_view_t, q15) ==
                  RIC_AUDIO_Q15_OVERLAY_SAMPLES * sizeof(int32_t) / 2u,
              "Q15 view must occupy the upper half of the output block");
static_assert(sizeof(ric_audio_q15_overlay_t) ==
                  RIC_AUDIO_Q15_OVERLAY_SAMPLES * sizeof(int32_t),
              "Q15 overlay must not increase output-block storage");
#else
_Static_assert(sizeof(ric_stereo_q15_buffer_t) ==
                   RIC_AUDIO_Q15_OVERLAY_SAMPLES * sizeof(int16_t),
               "Q15 overlay must contain exactly 32 stereo frames");
_Static_assert(offsetof(ric_audio_q15_effect_view_t, q15) ==
                   RIC_AUDIO_Q15_OVERLAY_SAMPLES * sizeof(int32_t) / 2u,
               "Q15 view must occupy the upper half of the output block");
_Static_assert(sizeof(ric_audio_q15_overlay_t) ==
                   RIC_AUDIO_Q15_OVERLAY_SAMPLES * sizeof(int32_t),
               "Q15 overlay must not increase output-block storage");
#endif

static inline int32_t ric_audio_q15_overlay_pack(ric_audio_q15_overlay_t *block,
                                                  uint32_t frames)
{
    uint32_t i;
    if (!block || frames != RIC_AUDIO_Q15_OVERLAY_FRAMES) return -1;
    /* Destination is the upper half, so descend to protect unread int32 data. */
    for (i = RIC_AUDIO_Q15_OVERLAY_SAMPLES; i > 0u; --i) {
        int32_t sample = block->mix_words[i - 1u];
        if (sample > 32767) sample = 32767;
        if (sample < -32768) sample = -32768;
        block->effect_view.q15.samples[i - 1u] = (int16_t)sample;
    }
    return 0;
}

static inline ric_stereo_q15_buffer_t *ric_audio_q15_overlay_buffer(
    ric_audio_q15_overlay_t *block)
{
    return block ? &block->effect_view.q15 : 0;
}

static inline int32_t ric_audio_q15_overlay_expand(ric_audio_q15_overlay_t *block,
                                                    uint32_t frames)
{
    uint32_t i;
    if (!block || frames != RIC_AUDIO_Q15_OVERLAY_FRAMES) return -1;
    /* Source is the upper half, so ascend after each Q15 sample is read. */
    for (i = 0u; i < RIC_AUDIO_Q15_OVERLAY_SAMPLES; ++i)
        block->mix_words[i] = block->effect_view.q15.samples[i];
    return 0;
}

#endif
