// SPDX-License-Identifier: GPL-3.0-only
// End-to-end host test: streaming bridge -> real Rings C ABI -> pinned DSP.
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "rings_clouds_abi.h"
#include "rings_stereo_reverb.h"
#include "firmware/src/rings_stereo_render.h"
#include "firmware/src/rings_owner_stream_bridge.h"

static void init(uint32_t model)
{
    assert(ric_dsp_construct() == 0);
    assert(ric_dsp_init(48000u, 20000u) == 0);
    assert(ric_rings_set_model(model) == 0);
    assert(ric_rings_set_polyphony(4u) == 0);
}

static ric_rings_voice_command_t captured_commands[32] = {};
static uint64_t captured_command_frames[32] = {};
static uint64_t captured_render_frames = 0u;
static uint32_t captured_command_count = 0u;

static int32_t capture_process(
    const ric_rings_performance_t* performance, const ric_rings_patch_t* patch,
    const float* input, float* out, float* aux, uint32_t frames,
    const ric_rings_voice_command_t* commands, uint32_t count,
    const ric_rings_strum_event_t* strum_events, uint32_t strum_count)
{
    assert(captured_command_count + count <= 32u);
    for (uint32_t i = 0; i < count; ++i) {
        captured_commands[captured_command_count] = commands[i];
        captured_command_frames[captured_command_count] =
            captured_render_frames + commands[i].sample_offset;
        ++captured_command_count;
    }
    const int32_t result =
        ric_rings_process_voice_commands_and_strum_events(
            performance, patch, input, out, aux, frames, commands, count,
            strum_events, strum_count);
    captured_render_frames += frames;
    return result;
}

static void render(uint32_t model, bool with_event,
                   float *all_out, float *all_aux)
{
    init(model);
    ric::rings_event::OwnerStream stream = {};
    ric::rings_event::OwnerStreamOps ops = {};
    ric::rings_event::PendingVoiceCommand pending_overflow[64] = {};
    assert(ric::rings_event::OwnerStreamInit(&stream, 4u, pending_overflow));
    ric::rings_event::OwnerStreamBindAbi(&ops);
    ric_rings_performance_t performance = {
        0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4
    };
    const ric_rings_patch_t patch = {0.43f, 0.61f, 0.72f, 0.28f};
    float input[32] = {};

    ric_rings_event_storage_t storage = {};
    for (uint32_t block = 0; block < 8u; ++block) {
        ric_rings_event_transaction_t* transaction =
            ric::rings_event::OwnerStreamBeginTransaction(&storage);
        ric_rings_event_transaction_init(transaction, 32u);
        if (with_event && block == 0u) {
            const uint8_t notes[3] = {60u, 64u, 67u};
            ric_rings_note_group_t group = {};
            group.sample_offset = 10u;
            group.owner_id = 100u;
            group.kind = RIC_RINGS_NOTE_ON;
            group.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
            group.note_count = 3u;
            group.velocity = 96u;
            for (uint32_t i = 0; i < 3u; ++i) group.notes[i] = notes[i];
            assert(ric_rings_note_group_valid(&group, 32u));
            assert(ric_rings_event_push_sequencer(transaction, &group));

            const uint8_t arp_note[1] = {72u};
            ric_rings_note_group_t arp = {};
            arp.sample_offset = 18u;
            arp.owner_id = 200u;
            arp.kind = RIC_RINGS_NOTE_ON;
            arp.source = RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR;
            arp.note_count = 1u;
            arp.velocity = 88u;
            arp.notes[0] = arp_note[0];
            assert(ric_rings_note_group_valid(&arp, 32u));
            assert(ric_rings_event_push_arp(transaction, &arp));
        } else if (with_event && block == 2u) {
            const uint8_t notes[3] = {60u, 64u, 67u};
            ric_rings_note_group_t group = {};
            group.sample_offset = 0u;
            group.owner_id = 100u;
            group.kind = RIC_RINGS_NOTE_OFF;
            group.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
            group.note_count = 3u;
            group.velocity = 0u;
            for (uint32_t i = 0; i < 3u; ++i) group.notes[i] = notes[i];
            assert(ric_rings_note_group_valid(&group, 32u));
            assert(ric_rings_event_push_sequencer(transaction, &group));

            const uint8_t arp_note[1] = {72u};
            ric_rings_note_group_t arp = {};
            arp.sample_offset = 5u;
            arp.owner_id = 200u;
            arp.kind = RIC_RINGS_NOTE_OFF;
            arp.source = RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR;
            arp.note_count = 1u;
            arp.velocity = 0u;
            arp.notes[0] = arp_note[0];
            assert(ric_rings_note_group_valid(&arp, 32u));
            assert(ric_rings_event_push_arp(transaction, &arp));
        }
        assert(ric_rings_event_transaction_validate(transaction));
        const int32_t frames = ric::rings_event::OwnerStreamProcess(
            &stream, &ops, &performance, &patch, input, 32u,
            &storage, RIC_RINGS_OWNER_STREAM_MAX_OUTPUT);
        assert(frames == 32);
        for (int32_t i = 0; i < frames; ++i) {
            assert(std::isfinite(storage.workspace.rings_out[i]));
            assert(std::isfinite(storage.workspace.rings_aux[i]));
            all_out[block * 32u + (uint32_t)i] = storage.workspace.rings_out[i];
            all_aux[block * 32u + (uint32_t)i] = storage.workspace.rings_aux[i];
        }
    }
}

static void test_owner_steal_reset_reaches_real_dsp()
{
    init(0u);
    ric::rings_event::OwnerStream stream = {};
    ric::rings_event::OwnerStreamOps ops = {};
    ric::rings_event::PendingVoiceCommand pending_overflow[64] = {};
    assert(ric::rings_event::OwnerStreamInit(&stream, 4u, pending_overflow));
    ric::rings_event::OwnerStreamBindAbi(&ops);
    ops.process = capture_process;
    captured_command_count = 0u;
    captured_render_frames = 0u;

    ric_rings_performance_t performance = {
        0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4
    };
    const ric_rings_patch_t patch = {0.43f, 0.61f, 0.72f, 0.28f};
    float input[64] = {};

    // Release a four-note chord, then repeatedly steal its ringing tails.
    // Lane 0 is stolen again in a later 24-frame DSP chunk; held owners are
    // never eligible for stealing.
    ric_rings_event_storage_t storage = {};
    ric_rings_event_transaction_t* transaction =
        ric::rings_event::OwnerStreamBeginTransaction(&storage);
    ric_rings_event_transaction_init(transaction, 64u);
    const uint8_t initial_notes[4] = {48u, 51u, 54u, 57u};
    ric_rings_note_group_t initial_on = {};
    initial_on.sample_offset = 0u;
    initial_on.owner_id = 100u;
    initial_on.kind = RIC_RINGS_NOTE_ON;
    initial_on.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
    initial_on.note_count = 4u;
    initial_on.velocity = 100u;
    for (uint32_t i = 0; i < 4u; ++i) initial_on.notes[i] = initial_notes[i];
    assert(ric_rings_note_group_valid(&initial_on, 64u));
    assert(ric_rings_event_push_sequencer(transaction, &initial_on));

    ric_rings_note_group_t initial_off = initial_on;
    initial_off.sample_offset = 4u;
    initial_off.kind = RIC_RINGS_NOTE_OFF;
    initial_off.velocity = 0u;
    assert(ric_rings_note_group_valid(&initial_off, 64u));
    assert(ric_rings_event_push_sequencer(transaction, &initial_off));

    const uint16_t steal_offsets[5] = {12u, 18u, 24u, 30u, 36u};
    for (uint32_t i = 0; i < 4u; ++i) {
        const uint8_t note = static_cast<uint8_t>(60u + i * 3u);
        ric_rings_note_group_t on = {};
        on.sample_offset = steal_offsets[i];
        on.owner_id = static_cast<uint16_t>(104u + i);
        on.kind = RIC_RINGS_NOTE_ON;
        on.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
        on.note_count = 1u;
        on.velocity = 100u;
        on.notes[0] = note;
        assert(ric_rings_note_group_valid(&on, 64u));
        assert(ric_rings_event_push_sequencer(transaction, &on));

        ric_rings_note_group_t off = on;
        off.sample_offset = static_cast<uint16_t>(steal_offsets[i] + 1u);
        off.kind = RIC_RINGS_NOTE_OFF;
        off.velocity = 0u;
        assert(ric_rings_note_group_valid(&off, 64u));
        assert(ric_rings_event_push_sequencer(transaction, &off));
    }

    ric_rings_note_group_t final_on = {};
    final_on.sample_offset = steal_offsets[4];
    final_on.owner_id = 108u;
    final_on.kind = RIC_RINGS_NOTE_ON;
    final_on.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
    final_on.note_count = 1u;
    final_on.velocity = 100u;
    final_on.notes[0] = 72u;
    assert(ric_rings_note_group_valid(&final_on, 64u));
    assert(ric_rings_event_push_sequencer(transaction, &final_on));

    assert(ric_rings_event_transaction_validate(transaction));
    assert(ric::rings_event::OwnerStreamProcess(
        &stream, &ops, &performance, &patch, input, 64u, &storage,
        RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) == 64);

    assert(captured_command_count == 17u);
    uint32_t reset_count = 0u;
    uint64_t reset_frames[5] = {};
    for (uint32_t i = 0; i < captured_command_count; ++i) {
        const ric_rings_voice_command_t& command = captured_commands[i];
        if (command.reset_before_note_on) {
            assert(reset_count < 5u);
            assert(command.kind == RIC_RINGS_ABI_NOTE_ON);
            assert(command.owner_id >= 104u && command.owner_id <= 108u);
            const uint8_t expected_voice =
                command.owner_id == 108u ? 0u :
                static_cast<uint8_t>(command.owner_id - 104u);
            assert(command.voice == expected_voice);
            reset_frames[reset_count] = captured_command_frames[i];
            assert(captured_command_frames[i] ==
                   ric_rate_event_frame(steal_offsets[command.owner_id - 104u],
                                        0u));
            ++reset_count;
        }
    }
    assert(reset_count == 5u);
    assert(stream.allocator.voices[0].owned);
    assert(stream.allocator.voices[0].owner_id == 108u);
    for (uint32_t voice = 1u; voice < 4u; ++voice)
        assert(!stream.allocator.voices[voice].owned &&
               stream.allocator.voices[voice].tail_active);
    assert(reset_frames[0] / RIC_RATE_PART_MAX_FRAMES !=
           reset_frames[4] / RIC_RATE_PART_MAX_FRAMES);
    assert(stream.pending_count == 0u);
}

static void test_fir_delayed_commands_reach_real_dsp_next_block()
{
    init(0u);
    ric::rings_event::OwnerStream stream = {};
    ric::rings_event::OwnerStreamOps ops = {};
    ric::rings_event::PendingVoiceCommand pending_overflow[64] = {};
    assert(ric::rings_event::OwnerStreamInit(&stream, 4u, pending_overflow));
    ric::rings_event::OwnerStreamBindAbi(&ops);
    ops.process = capture_process;
    captured_command_count = 0u;
    captured_render_frames = 0u;

    ric_rings_performance_t performance = {
        0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4
    };
    const ric_rings_patch_t patch = {0.43f, 0.61f, 0.72f, 0.28f};
    float input[32] = {};

    ric_rings_event_storage_t storage = {};
    ric_rings_event_transaction_t* first =
        ric::rings_event::OwnerStreamBeginTransaction(&storage);
    ric_rings_event_transaction_init(first, 32u);
    ric_rings_note_group_t on = {};
    on.sample_offset = 28u;
    on.owner_id = 501u;
    on.kind = RIC_RINGS_NOTE_ON;
    on.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
    on.note_count = 1u;
    on.velocity = 96u;
    on.notes[0] = 69u;
    assert(ric_rings_note_group_valid(&on, 32u));
    assert(ric_rings_event_push_sequencer(first, &on));

    ric_rings_note_group_t off = on;
    off.sample_offset = 30u;
    off.kind = RIC_RINGS_NOTE_OFF;
    off.velocity = 0u;
    assert(ric_rings_note_group_valid(&off, 32u));
    assert(ric_rings_event_push_sequencer(first, &off));
    assert(ric_rings_event_transaction_validate(first));

    const uint64_t expected_on = ric_rate_event_frame(28u, 0u);
    const uint64_t expected_off = ric_rate_event_frame(30u, 0u);
    assert(expected_on >= 35u && expected_off >= 35u);
    assert(ric::rings_event::OwnerStreamProcess(
        &stream, &ops, &performance, &patch, input, 32u, &storage,
        RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) == 32);
    assert(stream.pending_count == 2u);
    assert(captured_command_count == 0u);
    assert(captured_render_frames == 0u);  // the delayed event leaves the first block idle.

    ric_rings_event_transaction_t* second =
        ric::rings_event::OwnerStreamBeginTransaction(&storage);
    ric_rings_event_transaction_init(second, 32u);
    assert(ric_rings_event_transaction_validate(second));
    const uint32_t first_active_chunk =
        stream.pending[0].sample_offset / RIC_RATE_PART_MAX_FRAMES;
    captured_render_frames = stream.rings_frames +
        first_active_chunk * RIC_RATE_PART_MAX_FRAMES;
    const uint32_t expected_render_frames =
        35u - first_active_chunk * RIC_RATE_PART_MAX_FRAMES;
    assert(ric::rings_event::OwnerStreamProcess(
        &stream, &ops, &performance, &patch, input, 32u, &storage,
        RIC_RINGS_OWNER_STREAM_MAX_OUTPUT) == 32);

    assert(captured_render_frames == 70u);
    assert(captured_command_count == 2u);
    assert(captured_commands[0].kind == RIC_RINGS_ABI_NOTE_ON);
    assert(captured_commands[1].kind == RIC_RINGS_ABI_NOTE_OFF);
    assert(captured_commands[0].owner_id == 501u &&
           captured_commands[1].owner_id == 501u);
    assert(captured_command_frames[0] == expected_on);
    assert(captured_command_frames[1] == expected_off);
    assert(expected_render_frames > 0u);
    assert(stream.pending_count == 0u);
    assert(stream.rings_frames == 70u);
    assert(!stream.allocator.voices[0].owned);
}

static void test_clouds_workspace_q15_lifetime() {
    init(0u);
    ric_rings_event_storage_t storage = {};
    ric_rings_event_transaction_t* transaction =
        ric::rings_event::OwnerStreamBeginTransaction(&storage);
    ric_rings_event_transaction_init(transaction, 32u);
    assert(ric_rings_event_transaction_validate(transaction));
    ric_rings_event_workspace_t* workspace =
        ric::rings_event::OwnerStreamBeginWorkspace(&storage);

    int32_t source[64] = {};
    int32_t destination[64] = {};
    for (uint32_t i = 0u; i < 64u; ++i)
        source[i] = static_cast<int32_t>(i * 700u) - 22000;
    assert(ric_audio_pack_q15_stereo(
        source, workspace->effects_q15.samples, 32u));
    assert(ric_audio_unpack_q15_stereo(
        workspace->effects_q15.samples, destination, 32u));

    ric_clouds_params_t params = {
        0.5f, 0.5f, 0.0f, 0.5f, 0.5f, 1.0f, 0.5f, 0.0f, 0.0f,
        0u, RIC_CLOUDS_MODE_GRANULAR, 1u
    };
    assert(ric_clouds_set_params(&params) == 0);
    ric_clouds_prepare();
    int16_t before[64] = {};
    for (uint32_t i = 0u; i < 64u; ++i)
        before[i] = workspace->effects_q15.samples[i];
    ric_clouds_process(&workspace->effects_q15, &workspace->effects_q15, 32u);
    for (uint32_t i = 0u; i < 64u; ++i)
        assert(workspace->effects_q15.samples[i] == before[i]);

    /* The non-bypass granular path is also exact-in-place safe. */
    params.bypass = 0u;
    params.dry_wet = 1.0f;
    assert(ric_clouds_set_params(&params) == 0);
    ric_clouds_prepare();
    ric_clouds_process(&workspace->effects_q15, &workspace->effects_q15, 32u);
    assert(ric_reverb_process(workspace->effects_q15.samples,
                              workspace->effects_q15.samples, 32u) == 0);
    assert(ric_audio_unpack_q15_stereo(
        workspace->effects_q15.samples, destination, 32u));
}

static void test_clouds_modes_and_bypass()
{
    assert(ric_dsp_init(48000u, 20000u) == 0);
    {
        ric_dsp_sizes_t sizes = {};
        int16_t input[2] = {24000, -12000}, output[2] = {};
        ric_dsp_get_sizes(&sizes);
        assert(sizes.reverb_state_bytes >= RIC_REVERB_MEMORY_BYTES);
        assert(sizes.reverb_state_bytes <= 7000u);
        assert(ric_reverb_set_params(30000u, 10000u, 32767u, 1u) == 0);
        assert(ric_reverb_process(input, output, 1u) == 0);
        assert(output[0] == input[0] && output[1] == input[1]);
        assert(ric_reverb_tail_active());
        ric_reverb_clear();
        assert(ric_reverb_tail_active());
        assert(ric_reverb_process(input, output, 0u) == 0);
        assert(!ric_reverb_tail_active());
    }
    ric_clouds_params_t params = {
        0.5f, 0.5f, 0.0f, 0.5f, 0.5f, 1.0f, 0.5f, 0.0f, 0.0f,
        0u, RIC_CLOUDS_MODE_GRANULAR, 1u
    };
    assert(ric_clouds_set_params(&params) == 0);
    ric_clouds_params_t readback = {};
    assert(ric_clouds_get_params(&readback) == 0);
    assert(readback.playback_mode == RIC_CLOUDS_MODE_GRANULAR);
    assert(readback.bypass == 1u);

    ric_stereo_q15_buffer_t input = {}, output = {};
    for (uint32_t i = 0; i < 64u; ++i)
        input.samples[i] = static_cast<int16_t>((static_cast<int32_t>(i) * 997) - 31000);
    for (uint32_t mode = 0; mode < RIC_CLOUDS_MODE_COUNT; ++mode) {
        params.playback_mode = mode;
        params.bypass = 1u;
        assert(ric_clouds_set_params(&params) == 0);
        ric_clouds_prepare(); /* mode transitions and buffer preparation are main-loop work */
        for (uint32_t i = 0; i < 64u; ++i)
            output.samples[i] = 0;
        ric_clouds_process(&input, &output, 32u);
        for (uint32_t i = 0; i < 64u; ++i)
            assert(output.samples[i] == input.samples[i]);
        assert(ric_clouds_get_params(&readback) == 0);
        assert(readback.playback_mode == mode && readback.bypass == 1u);

        /* Exercise each real playback path with bypass off after its mode is prepared. */
        params.bypass = 0u;
        params.dry_wet = 1.0f;
        assert(ric_clouds_set_params(&params) == 0);
        ric_clouds_prepare();
        for (uint32_t block = 0; block < 8u; ++block)
            ric_clouds_process(&input, &output, 32u);
    }
    params.playback_mode = RIC_CLOUDS_MODE_COUNT;
    assert(ric_clouds_set_params(&params) == -1);
    params.playback_mode = RIC_CLOUDS_MODE_SPECTRAL;
    params.bypass = 2u;
    assert(ric_clouds_set_params(&params) == -1);
}

int main()
{
    assert(ric_dsp_abi_version() == 0x00010003u);
    ric_rings_performance_t initial_performance = {0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4};
    const ric_rings_patch_t initial_patch = {0.43f, 0.61f, 0.72f, 0.28f};
    assert(ric_rings_validate_stream_inputs(&initial_performance, &initial_patch) == -1);
    assert(ric_dsp_construct() == 0);
    {
        ric_stereo_q15_buffer_t clouds_input = {};
        ric_stereo_q15_buffer_t clouds_output = {};
        clouds_input.samples[0] = 1234;
        clouds_input.samples[1] = -2345;
        clouds_output.samples[0] = 111;
        clouds_output.samples[1] = -222;
        ric_clouds_process(&clouds_input, &clouds_output, 1u);
        assert(clouds_output.samples[0] == 111 &&
               clouds_output.samples[1] == -222);
    }
    init(0u);
    assert(ric_rings_validate_stream_inputs(&initial_performance, &initial_patch) == 0);
    for (uint32_t model = 0u; model < 5u; ++model) {
        float quiet_out[256] = {}, quiet_aux[256] = {};
        float event_out[256] = {}, event_aux[256] = {};
        render(model, false, quiet_out, quiet_aux);
        render(model, true, event_out, event_aux);

        for (uint32_t i = 0u; i < 10u; ++i) {
            assert(event_out[i] == quiet_out[i]);
            assert(event_aux[i] == quiet_aux[i]);
        }
        bool response = false;
        for (uint32_t i = 10u; i < 256u; ++i) {
            response = response ||
                std::fabs(event_out[i] - quiet_out[i]) > 1.0e-9f ||
                std::fabs(event_aux[i] - quiet_aux[i]) > 1.0e-9f;
        }
        assert(response);
    }
    test_owner_steal_reset_reaches_real_dsp();
    test_fir_delayed_commands_reach_real_dsp_next_block();
    test_clouds_workspace_q15_lifetime();
    test_clouds_modes_and_bypass();
    std::puts("PASS: real Rings C ABI streaming bridge, five models, four Clouds modes, bypass, 8 continuous blocks and sample-positioned sequencer/ARP owner commands, explicit steal resets and FIR-delayed next-block dispatch");
    return 0;
}
