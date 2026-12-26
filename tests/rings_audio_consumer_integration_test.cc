// SPDX-License-Identifier: GPL-3.0-only
// Host integration smoke test for the live CPU1 Rings consumer boundary.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_audio_consumer.h"
#include "rings_clouds_abi.h"
#include "rings_parameter_adapter.h"
#include "rings_event_transaction_storage.h"
#include "rings_note_group_source.h"
#include "marbles_rings_trigger_bridge.h"
#include "marbles_routing.h"

int main(void) {
    const float *rings_out = 0;
    const float *rings_aux = 0;
    uint32_t output_frames = 0u;
    uint32_t rings_active = 1u;

    ric_rings_event_transaction_init(&ric_rings_event_storage.transaction, 32u);
    assert(ric_rings_event_transaction_validate(
        &ric_rings_event_storage.transaction) == 1);
    assert(ric_audio_consumer_init() == 0);
    assert(ric_audio_consumer_faulted() == 0u);
    {
        ric_rings_performance_t performance = {};
        ric_rings_patch_t patch = {};
        uint32_t model = 0u;
        ric_rings_parameter_defaults(&performance, &patch);
        assert(ric_rings_parameter_model_from_slot(3u, &model));
        assert(ric_rings_parameter_patch_from_slots(&patch, 0u, 127u, 64u, 32u));
        assert(ric_rings_parameter_performance_from_slots(&performance, -12, 1u, 127u));
        assert(ric_rings_publish_controls(model, &performance, &patch) == 0);
        assert(ric_rings_get_model() == 0u);
    }

    assert(ric_audio_consumer_process(0, 32u, &rings_out, &rings_aux,
                                      &output_frames, &rings_active) == 0);
    assert(rings_out != 0 && rings_aux != 0);
    assert(output_frames == 32u);
    assert(rings_active == 0u);
    assert(ric_audio_consumer_lane_counts() == 0u);
    assert(ric_audio_consumer_faulted() == 0u);
    assert(ric_rings_get_model() == 3u);

    /* A rejected producer block must not permanently silence the CPU1
     * consumer. The next complete transaction must render normally. */
    ric_rings_event_transaction_init(&ric_rings_event_storage.transaction, 32u);
    ric_rings_event_transaction_fail_closed(&ric_rings_event_storage.transaction);
    assert(ric_audio_consumer_process(0, 32u, &rings_out, &rings_aux,
                                      &output_frames, &rings_active) != 0);
    assert(!rings_out && !rings_aux && output_frames == 0u && rings_active == 0u);
    assert(ric_audio_consumer_faulted() == 0u);
    ric_rings_event_transaction_init(&ric_rings_event_storage.transaction, 32u);
    assert(ric_rings_event_transaction_validate(&ric_rings_event_storage.transaction));
    assert(ric_audio_consumer_process(0, 16u, &rings_out, &rings_aux,
                                      &output_frames, &rings_active) != 0);
    assert(!rings_out && !rings_aux && output_frames == 0u && rings_active == 0u);
    assert(ric_audio_consumer_faulted() == 0u);

    /* Exercise a real producer transaction through the same consumer boundary,
     * including one owner-paired sample-positioned NOTE_ON/NOTE_OFF trigger. */
    ric_rings_event_transaction_init(&ric_rings_event_storage.transaction, 32u);
    {
        marbles_routing_t routing;
        marbles_rings_trigger_plan_t plan;
        ric_rings_owner_allocator_t owner_allocator;
        marbles_routing_init(&routing);
        ric_rings_owner_allocator_init(&owner_allocator);
        assert(marbles_rings_trigger_plan_build(
            &routing, 1u, 0u, 1u, 0u, 32u, &plan));
        assert(marbles_rings_trigger_plan_append(
            &plan, &routing, &owner_allocator, 60u, 0, 0,
            12u, 100u, &ric_rings_event_storage.transaction));
        assert(owner_allocator.last == 2u);
        assert(ric_rings_event_storage.transaction.sequencer.count == 4u);
        assert(ric_rings_event_storage.transaction.strum.count == 1u);
        assert(ric_rings_event_storage.transaction.strum.events[0].trigger_mask ==
            (RIC_RINGS_STRUM_T1 | RIC_RINGS_STRUM_T3));
    }
    assert(ric_rings_event_transaction_validate(
        &ric_rings_event_storage.transaction) == 1);
    assert(ric_audio_consumer_process(0, 32u, &rings_out, &rings_aux,
                                      &output_frames, &rings_active) == 0);
    assert(rings_out != 0 && rings_aux != 0);
    assert(output_frames == 32u);
    assert(rings_active == 1u);
    /* One-shot triggers release their owners but leave natural DSP tails. */
    const uint32_t counts = ric_audio_consumer_lane_counts();
    assert((counts & 255u) == 0u);
    assert((counts >> 8) > 0u && (counts >> 8) <= 4u);
    assert(ric_audio_consumer_faulted() == 0u);
    {
        float peak = 0.0f;
        for (uint32_t i = 0u; i < output_frames; ++i) {
            const float out_abs = rings_out[i] < 0.0f ? -rings_out[i] : rings_out[i];
            const float aux_abs = rings_aux[i] < 0.0f ? -rings_aux[i] : rings_aux[i];
            assert(rings_out[i] == rings_out[i]);
            assert(rings_aux[i] == rings_aux[i]);
            if (out_abs > peak) peak = out_abs;
            if (aux_abs > peak) peak = aux_abs;
        }
        assert(peak > 1.0e-7f);
    }

    /* The successful consumer has transitioned the transaction union into
     * its workspace, so exercise the actual in-place Clouds and reverb APIs. */
    for (uint32_t i = 0u; i < 2u * RIC_CLOUDS_MAX_BLOCK_FRAMES; ++i)
        ric_rings_event_storage.workspace.effects_q15.samples[i] = 0;
    ric_clouds_process(&ric_rings_event_storage.workspace.effects_q15,
                       &ric_rings_event_storage.workspace.effects_q15, 32u);
    assert(ric_reverb_process(
        ric_rings_event_storage.workspace.effects_q15.samples,
        ric_rings_event_storage.workspace.effects_q15.samples, 32u) == 0);

    /* Bypass must preserve every dry sample, including both channels and
     * full-scale endpoints, regardless of the selected Clouds mode. */
    ric_clouds_params_t saved = {};
    assert(ric_clouds_get_params(&saved) == 0);
    for (uint32_t mode = 0u; mode < RIC_CLOUDS_MODE_COUNT; ++mode) {
        ric_clouds_params_t params = saved;
        params.playback_mode = mode;
        params.bypass = 1u;
        assert(ric_clouds_set_params(&params) == 0);
        ric_clouds_prepare();
        ric_stereo_q15_buffer_t dry = {};
        ric_stereo_q15_buffer_t output = {};
        for (uint32_t i = 0u; i < 2u * RIC_CLOUDS_MAX_BLOCK_FRAMES; ++i)
            dry.samples[i] = (i & 1u) ? 32767 : -32768;
        ric_clouds_process(&dry, &output, RIC_CLOUDS_MAX_BLOCK_FRAMES);
        for (uint32_t i = 0u; i < 2u * RIC_CLOUDS_MAX_BLOCK_FRAMES; ++i)
            assert(output.samples[i] == dry.samples[i]);
        ric_clouds_process(&dry, &dry, RIC_CLOUDS_MAX_BLOCK_FRAMES);
        for (uint32_t i = 0u; i < 2u * RIC_CLOUDS_MAX_BLOCK_FRAMES; ++i)
            assert(dry.samples[i] == ((i & 1u) ? 32767 : -32768));
    }
    assert(ric_clouds_set_params(&saved) == 0);
    ric_clouds_prepare();

    /* Independent send controls publish a coherent pair. */
    assert(ric_reverb_get_sends() == 0u);
    assert(ric_reverb_set_sends(32767u, 0u) == 0);
    assert(ric_reverb_get_sends() == 32767u);
    assert(ric_reverb_set_sends(0u, 32767u) == 0);
    assert(ric_reverb_get_sends() == (32767u << 16));
    assert(ric_reverb_set_sends(0u, 0u) == 0);
    /* A send bus must never leak its dry input into the wet return. */
    {
        int16_t send[64] = {};
        int16_t wet[64] = {};
        send[0] = 24000;
        send[1] = -16000;
        ric_reverb_clear();
        assert(ric_reverb_set_params(24576u, 12000u, 32767u, 0u) == 0);
        assert(ric_reverb_process_wet(send, wet, 32u) == 0);
        for (uint32_t i = 0; i < 64u; ++i) assert(wet[i] == 0);
        send[0] = send[1] = 0;
        bool heard_tail = false;
        for (uint32_t block = 0; block < 40u; ++block) {
            assert(ric_reverb_process_wet(send, wet, 32u) == 0);
            for (uint32_t i = 0; i < 64u; ++i)
                if (wet[i] != 0) heard_tail = true;
        }
        assert(heard_tail);
        assert(ric_reverb_set_params(24576u, 12000u, 32767u, 1u) == 0);
        send[0] = 24000;
        assert(ric_reverb_process_wet(send, send, 32u) == 0);
        for (uint32_t i = 0; i < 64u; ++i) assert(send[i] == 0);
    }

    puts("CPU1 Rings consumer init, empty and owner-paired trigger dispatch, Clouds and master reverb passed.");
    return 0;
}
