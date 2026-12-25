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
// Render identical deterministic, initially unexcited owners. Changing pitch
// to the same value must not introduce the excitation visible on RETRIGGER.
constexpr size_t kProbeFrames = 24u * 32u;
void RenderPitchProbe(uint32_t model, uint8_t kind, uint8_t note,
                      float* probe_out, float* probe_aux, bool combined = false) {
    ric_rings_performance_t performance = {
        0u, 0u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4
    };
    const ric_rings_patch_t patch = {0.43f, 0.61f, 0.72f, 0.28f};
    float input[24] = {}, out[24] = {}, aux[24] = {};
    stmlib::Random::Seed(0x51ed270bu);
    InitModel(model);
    ric_rings_voice_command_t on = {};
    on.owner_id = 701u;
    on.source = RIC_RINGS_ABI_SOURCE_SEQUENCER;
    on.kind = RIC_RINGS_ABI_NOTE_ON;
    on.note = 60u;
    on.velocity = 100u;
    on.batch_count = 1u;
    on.batch_kind = RIC_RINGS_ABI_BATCH_NOTE_GROUP;
    Require(ric_rings_process_voice_commands(&performance, &patch, input,
                out, aux, 24u, &on, 1u) == 0, "quiet owner setup failed");

    performance.internal_exciter = 1u;
    ric_rings_voice_command_t event = on;
    event.kind = kind;
    event.sample_offset = 7u;
    event.note = note;
    event.velocity = kind == RIC_RINGS_ABI_RETRIGGER ? 100u : 0u;
    for (size_t i = 0; i < kProbeFrames; i += 24u) {
        const bool emit = i == 0u && kind != 0u;
        const int32_t status = combined
            ? ric_rings_process_voice_commands_and_strum_events(
                  &performance, &patch, input, probe_out + i, probe_aux + i,
                  24u, emit ? &event : nullptr, emit ? 1u : 0u, nullptr, 0u)
            : ric_rings_process_voice_commands(&performance, &patch, input,
                  probe_out + i, probe_aux + i, 24u,
                  emit ? &event : nullptr, emit ? 1u : 0u);
        Require(status == 0, "pitch excitation probe rejected");
    }
}

void TestPitchOnlyABI(uint32_t model) {
    float quiet[kProbeFrames], quiet_aux[kProbeFrames];
    float pitch[kProbeFrames], pitch_aux[kProbeFrames];
    float trigger[kProbeFrames], trigger_aux[kProbeFrames];
    RenderPitchProbe(model, 0u, 60u, quiet, quiet_aux);
    RenderPitchProbe(model, RIC_RINGS_ABI_PITCH, 60u, pitch, pitch_aux);
    RenderPitchProbe(model, RIC_RINGS_ABI_RETRIGGER, 60u, trigger, trigger_aux);
    double pitch_delta = 0.0, trigger_delta = 0.0;
    for (size_t i = 0; i < kProbeFrames; ++i) {
        Require(std::isfinite(pitch[i]) && std::isfinite(pitch_aux[i]),
                "pitch probe produced non-finite output");
        const double pl = pitch[i] - quiet[i], pr = pitch_aux[i] - quiet_aux[i];
        const double tl = trigger[i] - quiet[i], tr = trigger_aux[i] - quiet_aux[i];
        pitch_delta += pl * pl + pr * pr;
        trigger_delta += tl * tl + tr * tr;
    }
    std::printf("Pitch-only ABI model %u: pitch delta energy %.9g; trigger delta energy %.9g\n",
                model, pitch_delta, trigger_delta);
    Require(trigger_delta > 1.0e-10, "positive-control retrigger did not excite");
    Require(pitch_delta <= 1.0e-12 + trigger_delta * 1.0e-5,
            "pitch-only command produced excitation beyond tolerance");

    // Real changed-pitch event, then invalid native kind/metadata and stale owner.
    RenderPitchProbe(model, RIC_RINGS_ABI_PITCH, 67u, pitch, pitch_aux, true);
    ric_rings_performance_t performance = {
        0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4
    };
    const ric_rings_patch_t patch = {0.43f, 0.61f, 0.72f, 0.28f};
    float input[24] = {}, out[24], aux[24];
    ric_rings_voice_command_t event = {};
    event.owner_id = 701u;
    event.kind = RIC_RINGS_ABI_PITCH;
    event.source = RIC_RINGS_ABI_SOURCE_SEQUENCER;
    event.note = 72u;
    event.sample_offset = 7u;
    event.batch_count = 1u;
    event.batch_kind = RIC_RINGS_ABI_BATCH_NOTE_GROUP;
    double before = 0.0, after = 0.0;
    Require(ric_rings_voice_tail_energy(0u, &before) == 0,
            "pitch-only initial tail query failed");
    for (unsigned field = 0u; field < 8u; ++field) {
        ric_rings_voice_command_t bad = event;
        switch (field) {
            case 0u: bad.kind = 4u; break; // group PITCH is NOT native PITCH
            case 1u: bad.owner_id++; break;
            case 2u: bad.source = RIC_RINGS_ABI_SOURCE_MIDI; break;
            case 3u: bad.velocity = 1u; break;
            case 4u: bad.reset_before_note_on = 1u; break;
            case 5u: bad.trigger_mask = 1u; break;
            case 6u: bad.reserved[0] = 1u; break;
            case 7u: bad.sample_offset = 24u; break;
        }
        for (size_t i = 0; i < 24u; ++i) out[i] = 17.0f, aux[i] = -19.0f;
        Require(ric_rings_process_voice_commands(&performance, &patch, input,
                    out, aux, 24u, &bad, 1u) == -1,
                "invalid pitch-only ABI command accepted");
        for (size_t i = 0; i < 24u; ++i)
            Require(out[i] == 17.0f && aux[i] == -19.0f,
                    "invalid pitch-only command changed output");
        Require(ric_rings_voice_tail_energy(0u, &after) == 0 && after == before,
                "invalid pitch-only command changed tail state");
    }
    event.kind = RIC_RINGS_ABI_NOTE_OFF;
    event.note = 67u;
    Require(ric_rings_process_voice_commands(&performance, &patch, input,
                out, aux, 24u, &event, 1u) == 0, "pitch owner release failed");
    event.kind = RIC_RINGS_ABI_PITCH;
    Require(ric_rings_process_voice_commands(&performance, &patch, input,
                out, aux, 24u, &event, 1u) == -1, "released pitch owner accepted");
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
        TestPitchOnlyABI(model);
    }
    TestInvalidEventsDoNotTouchOutput();
    TestCloudsShortFrameStorageLifetime();
    std::puts("PASS: C ABI owner-command resets for all five Rings models");
    return 0;
}
