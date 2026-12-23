// SPDX-License-Identifier: GPL-3.0-only
// Runtime test for the C ABI's sample-positioned Rings event bridge.
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "rings_clouds_abi.h"
#include "stmlib/utils/random.h"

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

void TestOwnerCommandResetABI(uint32_t model) {
    ric_rings_performance_t performance = {
        0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4
    };
    const ric_rings_patch_t patch = {0.43f, 0.61f, 0.72f, 0.28f};
    float input[24] = {};
    float out[24] = {}, aux[24] = {};

    stmlib::Random::Seed(0x6a09e667u);
    InitModel(model);

    ric_rings_voice_command_t initial = {};
    initial.sample_offset = 0u;
    initial.owner_id = 600u;
    initial.kind = RIC_RINGS_ABI_NOTE_ON;
    initial.source = RIC_RINGS_ABI_SOURCE_MIDI;
    initial.voice = 0u;
    initial.note = 12u;
    initial.velocity = 100u;
    initial.batch_index = 0u;
    initial.batch_count = 1u;
    initial.batch_kind = RIC_RINGS_ABI_BATCH_NOTE_GROUP;
    Require(ric_rings_process_voice_commands(
                &performance, &patch, input, out, aux, 24u,
                &initial, 1u) == 0,
            "owner-command C ABI initial NOTE_ON failed");

    for (int block = 0; block < 3; ++block) {
        Require(ric_rings_process_voice_commands(
                    &performance, &patch, input, out, aux, 24u,
                    nullptr, 0u) == 0,
                "owner-command C ABI tail-drain block failed");
    }

    ric_rings_voice_command_t steal = {};
    steal.sample_offset = 19u;
    steal.owner_id = 602u;
    steal.kind = RIC_RINGS_ABI_NOTE_ON;
    steal.source = RIC_RINGS_ABI_SOURCE_MIDI;
    steal.voice = 0u;
    steal.note = 24u;
    steal.velocity = 100u;
    steal.batch_index = 0u;
    steal.batch_count = 1u;
    steal.batch_kind = RIC_RINGS_ABI_BATCH_NOTE_GROUP;
    steal.reset_before_note_on = 1u;
    Require(ric_rings_process_voice_commands(
                &performance, &patch, input, out, aux, 24u,
                &steal, 1u) == 0,
            "sample-positioned stolen NOTE_ON rejected by C ABI");

    double before_energy = 0.0;
    uint32_t drained = 1u;
    Require(ric_rings_voice_tail_energy(0u, &before_energy) == 0 &&
                std::isfinite(before_energy),
            "owner-command C ABI tail-energy query failed");
    Require(ric_rings_voice_tail_drained(0u, &drained) == 0 && drained == 0u,
            "active replacement owner was reported drained");

    ric_rings_voice_command_t duplicate[2] = {};
    duplicate[0].sample_offset = 0u;
    duplicate[0].owner_id = 603u;
    duplicate[0].kind = RIC_RINGS_ABI_NOTE_ON;
    duplicate[0].source = RIC_RINGS_ABI_SOURCE_MIDI;
    duplicate[0].voice = 0u;
    duplicate[0].note = 26u;
    duplicate[0].velocity = 100u;
    duplicate[0].batch_count = 1u;
    duplicate[0].batch_kind = RIC_RINGS_ABI_BATCH_NOTE_GROUP;
    duplicate[0].reset_before_note_on = 1u;
    duplicate[1] = duplicate[0];
    duplicate[1].sample_offset = 10u;
    duplicate[1].owner_id = 604u;
    duplicate[1].note = 28u;

    for (size_t i = 0; i < 24u; ++i) out[i] = 17.0f, aux[i] = -19.0f;
    Require(ric_rings_process_voice_commands(
                &performance, &patch, input, out, aux, 24u,
                duplicate, 2u) == -1,
            "duplicate same-lane reset markers were accepted by C ABI");
    for (size_t i = 0; i < 24u; ++i)
        Require(out[i] == 17.0f && aux[i] == -19.0f,
                "rejected owner reset changed C ABI output buffers");

    double after_energy = 0.0;
    Require(ric_rings_voice_tail_energy(0u, &after_energy) == 0 &&
                after_energy == before_energy,
            "rejected owner reset changed C ABI DSP state");
    Require(ric_rings_voice_tail_drained(0u, &drained) == 0 && drained == 0u,
            "rejected owner reset changed C ABI owner drain state");
}

void TestCloudsShortFrameStorageLifetime() {
    InitModel(0u);
    ric_clouds_prepare();

    ric_stereo_q15_buffer_t input = {};
    ric_stereo_q15_buffer_t output = {};
    ric_stereo_q15_buffer_t exact_alias = {};
    ric_stereo_q15_buffer_t overlap[2] = {};
    for (size_t i = 0; i < 64u; ++i) {
        input.samples[i] = static_cast<int16_t>((i * 193u) & 0x7fffu);
        output.samples[i] = static_cast<int16_t>(-static_cast<int32_t>(i * 97u));
        exact_alias.samples[i] = input.samples[i];
    }
    for (size_t i = 0; i < 64u; ++i) {
        overlap[0].samples[i] = static_cast<int16_t>(i * 71u);
        overlap[1].samples[i] = static_cast<int16_t>((i + 64u) * 71u);
    }

    ric_clouds_process(&input, &output, 32u);
    /* Both original typed buffer objects and their sample arrays remain valid. */
    for (size_t i = 0; i < 64u; ++i) {
        (void)input.samples[i];
        (void)output.samples[i];
    }

    ric_clouds_process(&exact_alias, &exact_alias, 32u);
    for (size_t i = 0; i < 64u; ++i)
        (void)exact_alias.samples[i];

    int16_t overlap_before[128] = {};
    for (size_t i = 0; i < 64u; ++i) {
        overlap_before[i] = overlap[0].samples[i];
        overlap_before[64u + i] = overlap[1].samples[i];
    }
    ric_clouds_process(&overlap[0],
        reinterpret_cast<ric_stereo_q15_buffer_t *>(
            &overlap[0].samples[1]), 32u);
    for (size_t i = 0; i < 64u; ++i) {
        Require(overlap[0].samples[i] == overlap_before[i],
                "partial-overlap Clouds input was not rejected");
        Require(overlap[1].samples[i] == overlap_before[64u + i],
                "partial-overlap Clouds output was not rejected");
    }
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
        TestOwnerCommandResetABI(model);
    }
    TestInvalidEventsDoNotTouchOutput();
    TestCloudsShortFrameStorageLifetime();
    std::puts("PASS: C ABI owner-command resets for all five Rings models");
    return 0;
}
