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
    assert(ric_audio_consumer_faulted() == 0u);
    assert(ric_rings_get_model() == 3u);

    /* Exercise a real producer transaction through the same consumer boundary,
     * including one owner-paired sample-positioned NOTE_ON/NOTE_OFF trigger. */
    ric_rings_event_transaction_init(&ric_rings_event_storage.transaction, 32u);
    {
        const uint8_t notes[1] = {60u};
        ric_rings_note_group_t note = {};
        assert(ric_rings_note_group_build(
            &note, 32u, 0u, RIC_RINGS_NOTE_ON,
            RIC_RINGS_NOTE_SOURCE_SEQUENCER, 0x2345u, 100u, notes, 1u));
        assert(ric_rings_event_push_sequencer(
            &ric_rings_event_storage.transaction, &note));
        note.kind = RIC_RINGS_NOTE_OFF;
        note.velocity = 0u;
        assert(ric_rings_event_push_sequencer(
            &ric_rings_event_storage.transaction, &note));
        assert(ric_rings_event_push_strum(
            &ric_rings_event_storage.transaction, 0u, RIC_RINGS_STRUM_T1));
    }
    assert(ric_rings_event_transaction_validate(
        &ric_rings_event_storage.transaction) == 1);
    assert(ric_audio_consumer_process(0, 32u, &rings_out, &rings_aux,
                                      &output_frames, &rings_active) == 0);
    assert(rings_out != 0 && rings_aux != 0);
    assert(output_frames == 32u);
    assert(rings_active == 1u);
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

    puts("CPU1 Rings consumer init, empty and owner-paired trigger dispatch, Clouds and master reverb passed.");
    return 0;
}
