// SPDX-License-Identifier: GPL-3.0-only
// Host tests for the no-extra-storage 32-frame Q15 audio-buffer overlay.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_audio_q15_overlay.h"

static int16_t clamp_q15(int32_t value) {
    if (value > 32767) return 32767;
    if (value < -32768) return -32768;
    return (int16_t)value;
}

int main(void) {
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
