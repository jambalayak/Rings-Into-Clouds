// SPDX-License-Identifier: GPL-3.0-only
// End-to-end host test: streaming bridge -> real Rings C ABI -> pinned DSP.
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "rings_clouds_abi.h"
#include "rings_stereo_reverb.h"
#include "firmware/src/rings_stream_bridge.h"

static void init(uint32_t model)
{
    assert(ric_dsp_construct() == 0);
    assert(ric_dsp_init(48000u, 20000u) == 0);
    assert(ric_rings_set_model(model) == 0);
    assert(ric_rings_set_polyphony(1u) == 0);
}

static void render(uint32_t model, bool with_event,
                   float *all_out, float *all_aux)
{
    init(model);
    ric_rings_stream_t stream;
    ric_rings_stream_ops_t ops = {};
    ric_rings_stream_bind_abi(&ops);
    ric_rings_stream_init(&stream);
    ric_rings_performance_t performance = {
        0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4
    };
    const ric_rings_patch_t patch = {0.43f, 0.61f, 0.72f, 0.28f};
    float input[32] = {};
    float out[RIC_RINGS_STREAM_MAX_OUTPUT] = {};
    float aux[RIC_RINGS_STREAM_MAX_OUTPUT] = {};
    const ric_rings_stream_event_t event_t1 = {10u, RIC_RINGS_STRUM_T1};
    const ric_rings_stream_event_t event_t3 = {10u, RIC_RINGS_STRUM_T3};

    for (uint32_t block = 0; block < 8u; ++block) {
        const ric_rings_stream_event_t *events =
            with_event && block == 0u ? &event_t1 :
            (with_event && block == 1u ? &event_t3 : nullptr);
        const uint32_t event_count = events ? 1u : 0u;
        const int32_t frames = ric_rings_stream_process(
            &stream, &ops, &performance, &patch, input, 32u,
            events, event_count, out, aux, RIC_RINGS_STREAM_MAX_OUTPUT);
        assert(frames == 32);
        for (int32_t i = 0; i < frames; ++i) {
            assert(std::isfinite(out[i]));
            assert(std::isfinite(aux[i]));
            all_out[block * 32u + (uint32_t)i] = out[i];
            all_aux[block * 32u + (uint32_t)i] = aux[i];
        }
    }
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

    int16_t input[64], output[64];
    for (uint32_t i = 0; i < 64u; ++i)
        input[i] = static_cast<int16_t>((static_cast<int32_t>(i) * 997) - 31000);
    for (uint32_t mode = 0; mode < RIC_CLOUDS_MODE_COUNT; ++mode) {
        params.playback_mode = mode;
        params.bypass = 1u;
        assert(ric_clouds_set_params(&params) == 0);
        ric_clouds_prepare(); /* mode transitions and buffer preparation are main-loop work */
        for (uint32_t i = 0; i < 64u; ++i)
            output[i] = 0;
        ric_clouds_process(input, output, 32u);
        for (uint32_t i = 0; i < 64u; ++i)
            assert(output[i] == input[i]);
        assert(ric_clouds_get_params(&readback) == 0);
        assert(readback.playback_mode == mode && readback.bypass == 1u);

        /* Exercise each real playback path with bypass off after its mode is prepared. */
        params.bypass = 0u;
        params.dry_wet = 1.0f;
        assert(ric_clouds_set_params(&params) == 0);
        ric_clouds_prepare();
        for (uint32_t block = 0; block < 8u; ++block)
            ric_clouds_process(input, output, 32u);
    }
    params.playback_mode = RIC_CLOUDS_MODE_COUNT;
    assert(ric_clouds_set_params(&params) == -1);
    params.playback_mode = RIC_CLOUDS_MODE_SPECTRAL;
    params.bypass = 2u;
    assert(ric_clouds_set_params(&params) == -1);
}

int main()
{
    assert(ric_dsp_abi_version() == 0x00010002u);
    ric_rings_performance_t initial_performance = {0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4};
    const ric_rings_patch_t initial_patch = {0.43f, 0.61f, 0.72f, 0.28f};
    assert(ric_rings_validate_stream_inputs(&initial_performance, &initial_patch) == -1);
    assert(ric_dsp_construct() == 0);
    {
        int16_t clouds_input[2] = {1234, -2345};
        int16_t clouds_output[2] = {111, -222};
        ric_clouds_process(clouds_input, clouds_output, 1u);
        assert(clouds_output[0] == 111 && clouds_output[1] == -222);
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
    test_clouds_modes_and_bypass();
    std::puts("PASS: real Rings C ABI streaming bridge, five models, four Clouds modes, bypass, 8 continuous blocks and sample-positioned T1/T3 events");
    return 0;
}
