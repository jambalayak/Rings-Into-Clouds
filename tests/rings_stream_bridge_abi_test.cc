// SPDX-License-Identifier: GPL-3.0-only
// End-to-end host test: streaming bridge -> real Rings C ABI -> pinned DSP.
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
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
    const ric_rings_stream_event_t event = {10u, MARBLES_TRIGGER_MASK_T1};

    for (uint32_t block = 0; block < 8u; ++block) {
        const ric_rings_stream_event_t *events =
            with_event && block == 0u ? &event : nullptr;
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

int main()
{
    ric_rings_performance_t initial_performance = {0u, 1u, 0u, 0u, 0.0f, 60.0f, 0.0f, 4};
    const ric_rings_patch_t initial_patch = {0.43f, 0.61f, 0.72f, 0.28f};
    assert(ric_rings_validate_stream_inputs(&initial_performance, &initial_patch) == -1);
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
    std::puts("PASS: real Rings C ABI streaming bridge, all five models, 8 continuous blocks, exact 32-frame returns and sample-positioned T1 event");
    return 0;
}
