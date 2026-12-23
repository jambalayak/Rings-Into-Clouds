// SPDX-License-Identifier: GPL-3.0-only
// Runtime test for the C ABI's sample-positioned Rings event bridge.
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "rings_clouds_abi.h"

namespace {
void Require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

void InitModel(uint32_t model) {
    Require(ric_dsp_init(48000u, 20000u) == 0, "DSP init failed");
    Require(ric_rings_set_model(model) == 0, "valid model rejected");
    Require(ric_rings_set_polyphony(1u) == 0, "one-voice mode rejected");
}

void TestModelEvent(uint32_t model) {
    ric_rings_performance_t performance = {
        0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4
    };
    const ric_rings_patch_t patch = {0.43f, 0.61f, 0.72f, 0.28f};
    float input[24] = {};
    float quiet_out[24] = {}, quiet_aux[24] = {};
    float event_out[24] = {}, event_aux[24] = {};

    InitModel(model);
    Require(ric_rings_process(&performance, &patch, input,
                              quiet_out, quiet_aux, 24u) == 0,
            "legacy no-event C ABI call failed");

    InitModel(model);
    const ric_rings_strum_event_t event = {7u, 1u, 0u};
    Require(ric_rings_process_events(&performance, &patch, input,
                                     event_out, event_aux, 24u,
                                     &event, 1u) == 0,
            "sample-positioned C ABI event rejected");
    bool response_seen = false;
    for (size_t sample = 0; sample < 24u; ++sample) {
        Require(std::isfinite(event_out[sample]) &&
                    std::isfinite(event_aux[sample]),
                "C ABI event produced non-finite output");
        if (sample < event.sample_offset) {
            Require(event_out[sample] == quiet_out[sample] &&
                        event_aux[sample] == quiet_aux[sample],
                    "C ABI event changed output before its sample offset");
        } else {
            response_seen = response_seen ||
                std::fabs(event_out[sample] - quiet_out[sample]) > 1.0e-9f ||
                std::fabs(event_aux[sample] - quiet_aux[sample]) > 1.0e-9f;
        }
    }
    Require(response_seen, "C ABI event produced no post-event response");
}

void TestOwnerCommandAbiAndTailQueries(uint32_t model) {
    ric_rings_performance_t performance = {
        0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4
    };
    const ric_rings_patch_t patch = {0.43f, 0.61f, 0.72f, 0.28f};
    float input[24] = {};
    float out[24] = {}, aux[24] = {};
    InitModel(model);
    const ric_rings_voice_command_t note_on = {
        7u, 41u, RIC_RINGS_ABI_NOTE_ON, RIC_RINGS_ABI_SOURCE_SEQUENCER,
        0u, 60u, 100u, 0u, 0u, 1u,
        RIC_RINGS_ABI_BATCH_NOTE_GROUP, 0u, {0u, 0u}
    };
    Require(ric_rings_process_voice_commands(
                &performance, &patch, input, out, aux, 24u, &note_on, 1u) == 0,
            "owner-addressed NOTE_ON rejected by C ABI");
    for (size_t i = 0; i < 24u; ++i)
        Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
                "owner-addressed C ABI produced non-finite output");

    const ric_rings_voice_command_t note_off = {
        0u, 41u, RIC_RINGS_ABI_NOTE_OFF, RIC_RINGS_ABI_SOURCE_SEQUENCER,
        0u, 60u, 0u, 0u, 0u, 1u,
        RIC_RINGS_ABI_BATCH_NOTE_GROUP, 0u, {0u, 0u}
    };
    Require(ric_rings_process_voice_commands(
                &performance, &patch, input, out, aux, 24u, &note_off, 1u) == 0,
            "owner-addressed NOTE_OFF rejected by C ABI");
    double energy = 0.0;
    uint32_t drained = 0u;
    Require(ric_rings_voice_tail_energy(0u, &energy) == 0 &&
                std::isfinite(energy),
            "per-lane tail-energy query failed");
    Require(ric_rings_voice_tail_drained(0u, &drained) == 0 && drained <= 1u,
            "per-lane tail-drained query failed");
}

void TestDeliberateStealMarkerFailsClosed() {
    ric_rings_performance_t performance = {
        0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4
    };
    const ric_rings_patch_t patch = {0.43f, 0.61f, 0.72f, 0.28f};
    float input[24] = {};
    float out[24], aux[24];
    for (size_t i = 0; i < 24u; ++i) out[i] = aux[i] = 123.0f;
    InitModel(0u);
    const ric_rings_voice_command_t stolen_note = {
        7u, 42u, RIC_RINGS_ABI_NOTE_ON, RIC_RINGS_ABI_SOURCE_SEQUENCER,
        0u, 64u, 100u, 0u, 0u, 1u,
        RIC_RINGS_ABI_BATCH_NOTE_GROUP, 1u, {0u, 0u}
    };
    Require(ric_rings_process_voice_commands(
                &performance, &patch, input, out, aux, 24u,
                &stolen_note, 1u) == -1,
            "non-sample-exact deliberate-steal reset was accepted");
    for (size_t i = 0; i < 24u; ++i)
        Require(out[i] == 123.0f && aux[i] == 123.0f,
                "rejected deliberate-steal marker changed output buffers");
}

void TestInvalidEventsDoNotTouchOutput() {
    ric_rings_performance_t performance = {
        0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4
    };
    const ric_rings_patch_t patch = {0.43f, 0.61f, 0.72f, 0.28f};
    float input[24] = {};
    float out[24], aux[24];
    for (size_t i = 0; i < 24u; ++i) out[i] = aux[i] = 123.0f;
    InitModel(0u);
    const ric_rings_strum_event_t out_of_range = {24u, 1u, 0u};
    Require(ric_rings_process_events(&performance, &patch, input, out, aux,
                                     24u, &out_of_range, 1u) == -1,
            "out-of-range event was accepted");
    for (size_t i = 0; i < 24u; ++i)
        Require(out[i] == 123.0f && aux[i] == 123.0f,
                "invalid event changed an output buffer");

    const ric_rings_strum_event_t empty_source = {7u, 0u, 0u};
    Require(ric_rings_process_events(&performance, &patch, input, out, aux,
                                     24u, &empty_source, 1u) == -1,
            "empty event source mask was accepted");

    const ric_rings_strum_event_t duplicate_offsets[2] = {
        {7u, 1u, 0u}, {7u, 2u, 0u}
    };
    Require(ric_rings_process_events(&performance, &patch, input, out, aux,
                                     24u, duplicate_offsets, 2u) == -1,
            "duplicate event offsets were accepted");
    for (size_t i = 0; i < 24u; ++i)
        Require(out[i] == 123.0f && aux[i] == 123.0f,
                "duplicate-offset rejection changed an output buffer");

    Require(ric_rings_process_events(&performance, &patch, input, out, aux,
                                     0u, nullptr, 0u) == -1,
            "zero-length event block was accepted");
    const ric_rings_strum_event_t too_many[3] = {
        {1u, 1u, 0u}, {2u, 1u, 0u}, {3u, 1u, 0u}
    };
    Require(ric_rings_process_events(&performance, &patch, input, out, aux,
                                     24u, too_many, 3u) == -1,
            "more than two events were accepted");
}
}  // namespace

int main() {
    Require(ric_dsp_construct() == 0, "DSP construct failed");
    for (uint32_t model = 0u; model < 5u; ++model) {
        TestModelEvent(model);
        TestOwnerCommandAbiAndTailQueries(model);
    }
    TestInvalidEventsDoNotTouchOutput();
    TestDeliberateStealMarkerFailsClosed();
    std::puts("PASS: C ABI sample-positioned events for all five Rings models");
    return 0;
}
