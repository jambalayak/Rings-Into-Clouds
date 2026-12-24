// SPDX-License-Identifier: GPL-3.0-only
// Host tests for the no-extra-storage 32-frame Q15 audio-buffer overlay.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_audio_q15_overlay.h"
#include "rings_stereo_reverb.h"

static int16_t clamp_q15(int32_t value) {
    if (value > 32767) return 32767;
    if (value < -32768) return -32768;
    return (int16_t)value;
}


static ric_stereo_reverb_t reverb_state;

static void test_reverb_exact_in_place_on_overlay(void) {
    ric_audio_q15_overlay_t block = {{0}};
    int16_t expected[RIC_AUDIO_Q15_OVERLAY_SAMPLES];
    for (uint32_t i = 0u; i < RIC_AUDIO_Q15_OVERLAY_SAMPLES; ++i)
        block.mix_words[i] = (int32_t)(i * 401u) - 12000;
    assert(ric_audio_q15_overlay_pack(&block, RIC_AUDIO_Q15_OVERLAY_FRAMES) == 0);
    ric_stereo_q15_buffer_t* q15 = ric_audio_q15_overlay_buffer(&block);
    assert(q15 != 0);
    for (uint32_t i = 0u; i < RIC_AUDIO_Q15_OVERLAY_SAMPLES; ++i)
        expected[i] = q15->samples[i];

    ric_stereo_reverb_t uninitialised = {0};
    assert(ric_stereo_reverb_process(&uninitialised, q15->samples,
                                     q15->samples,
                                     RIC_AUDIO_Q15_OVERLAY_FRAMES) == -1);
    for (uint32_t i = 0u; i < RIC_AUDIO_Q15_OVERLAY_SAMPLES; ++i)
        assert(q15->samples[i] == expected[i]);

    ric_stereo_reverb_init(&reverb_state);
    assert(ric_stereo_reverb_set_params(&reverb_state, 24576u, 12000u,
                                        8192u, 1u) == 0);
    assert(ric_stereo_reverb_process(&reverb_state, q15->samples,
                                     q15->samples,
                                     RIC_AUDIO_Q15_OVERLAY_FRAMES) == 0);
    /* Bypass is dry but still advances the internal reverb tail state. */
    for (uint32_t i = 0u; i < RIC_AUDIO_Q15_OVERLAY_SAMPLES; ++i)
        assert(q15->samples[i] == expected[i]);
    assert(ric_stereo_reverb_tail_active(&reverb_state) == 1u);
    assert(ric_audio_q15_overlay_expand(&block, RIC_AUDIO_Q15_OVERLAY_FRAMES) == 0);
    for (uint32_t i = 0u; i < RIC_AUDIO_Q15_OVERLAY_SAMPLES; ++i)
        assert(block.mix_words[i] == expected[i]);
}

int main(void) {
    test_reverb_exact_in_place_on_overlay();
    ric_audio_q15_overlay_t block = {{0}};
    int32_t expected[RIC_AUDIO_Q15_OVERLAY_SAMPLES];
    for (uint32_t i = 0u; i < RIC_AUDIO_Q15_OVERLAY_SAMPLES; ++i) {
        const int32_t value = (int32_t)(i * 1301u) - 39000;
        block.mix_words[i] = value;
        expected[i] = value;
    }

    assert(ric_audio_q15_overlay_pack(&block, RIC_AUDIO_Q15_OVERLAY_FRAMES) == 0);
    ric_stereo_q15_buffer_t* q15 = ric_audio_q15_overlay_buffer(&block);
    assert(q15 != 0);
    assert((uintptr_t)q15 - (uintptr_t)&block ==
           RIC_AUDIO_Q15_OVERLAY_SAMPLES * sizeof(int32_t) / 2u);
    for (uint32_t i = 0u; i < RIC_AUDIO_Q15_OVERLAY_SAMPLES; ++i)
        assert(q15->samples[i] == clamp_q15(expected[i]));

    /* Model an in-place Clouds/reverb edit to the Q15 effect buffer. */
    q15->samples[0] = 1234;
    q15->samples[RIC_AUDIO_Q15_OVERLAY_SAMPLES - 1u] = -2345;
    assert(ric_audio_q15_overlay_expand(&block, RIC_AUDIO_Q15_OVERLAY_FRAMES) == 0);
    assert(block.mix_words[0] == 1234);
    assert(block.mix_words[RIC_AUDIO_Q15_OVERLAY_SAMPLES - 1u] == -2345);
    for (uint32_t i = 1u; i + 1u < RIC_AUDIO_Q15_OVERLAY_SAMPLES; ++i)
        assert(block.mix_words[i] == clamp_q15(expected[i]));

    /* Invalid block sizes and null inputs are rejected without changing data. */
    block.mix_words[0] = 77;
    assert(ric_audio_q15_overlay_pack(&block, RIC_AUDIO_Q15_OVERLAY_FRAMES - 1u) == -1);
    assert(block.mix_words[0] == 77);
    assert(ric_audio_q15_overlay_pack(0, RIC_AUDIO_Q15_OVERLAY_FRAMES) == -1);
    assert(ric_audio_q15_overlay_expand(0, RIC_AUDIO_Q15_OVERLAY_FRAMES) == -1);

    puts("Audio Q15 overlay: bounded 32-frame pack/expand, in-place edits and invalid-size guards passed.");
    return 0;
}
