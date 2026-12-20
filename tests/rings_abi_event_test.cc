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

void TestCloudsLifecycle() {
    int16_t input[64];
    int16_t output[64];
    for (size_t i = 0; i < 64u; ++i) {
        input[i] = static_cast<int16_t>((i * 97u) % 12000u - 6000);
        output[i] = 1234;
    }

    /* Construction alone is not permission to enter the Clouds DSP. */
    ric_clouds_process(input, output, 32u);
    for (size_t i = 0; i < 64u; ++i)
        Require(output[i] == 1234, "Clouds processed before DSP init");

    Require(ric_clouds_set_mode(0u) == -1,
            "Clouds mode accepted before DSP init");
    Require(ric_clouds_prepare() == -1,
            "Clouds Prepare accepted before DSP init");

    InitModel(0u);
    ric_clouds_params_t defaults = {};
    Require(ric_clouds_get_params(&defaults) == 0,
            "default Clouds parameter snapshot unavailable");
    Require(defaults.position == 0.5f && defaults.size == 0.5f &&
            defaults.pitch == 0.5f && defaults.density == 0.5f &&
            defaults.texture == 0.5f && defaults.dry_wet == 0.5f &&
            defaults.stereo_spread == 0.5f && defaults.feedback == 0.0f &&
            defaults.reverb == 0.0f && defaults.freeze == 0u,
            "Clouds default parameter mailbox was not initialised");
    Require(ric_clouds_set_mode(4u) == -1,
            "invalid Clouds mode was accepted");
    for (uint32_t mode = 0u; mode < 4u; ++mode) {
        for (size_t i = 0; i < 64u; ++i)
            output[i] = 1234;
        Require(ric_clouds_set_mode(mode) == 0,
                "valid Clouds playback mode rejected");
        ric_clouds_process(input, output, 32u);
        for (size_t i = 0; i < 64u; ++i)
            Require(output[i] == 1234,
                    "Clouds processed after mode change but before Prepare");
        Require(ric_clouds_prepare() == 0,
                "Clouds Prepare failed for valid playback mode");
    }

    /* Spectral uses both halves of the same pool and skips the unused
     * internal FX workspace/reverb. Exercise the actual phase-vocoder path. */
    for (size_t i = 0; i < 64u; ++i)
        output[i] = 0;
    ric_clouds_process(input, output, 32u);
    for (size_t i = 0; i < 64u; ++i)
        Require(output[i] >= -32768 && output[i] <= 32767,
                "Spectral processing produced an invalid sample");

    /* Returning from Spectral must restore the normal recording/workspace
     * partition before the next Prepare() and process call. */
    Require(ric_clouds_set_mode(0u) == 0,
            "Clouds failed to leave Spectral mode");
    for (size_t i = 0; i < 64u; ++i)
        output[i] = 1234;
    ric_clouds_process(input, output, 32u);
    for (size_t i = 0; i < 64u; ++i)
        Require(output[i] == 1234,
                "Clouds processed during Spectral-to-Granular transition before Prepare");
    Require(ric_clouds_prepare() == 0,
            "Clouds failed to restore normal workspace after Spectral");
    for (size_t i = 0; i < 64u; ++i)
        output[i] = 1234;
    ric_clouds_process(input, output, 32u);
    bool granular_wrote_output = false;
    for (size_t i = 0; i < 64u; ++i)
        granular_wrote_output = granular_wrote_output || output[i] != 1234;
    Require(granular_wrote_output,
            "Granular processing did not resume after Spectral workspace restoration");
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
    TestCloudsLifecycle();
    for (uint32_t model = 0u; model < 5u; ++model)
        TestModelEvent(model);
    TestInvalidEventsDoNotTouchOutput();
    std::puts("PASS: C ABI sample-positioned events for all five Rings models");
    return 0;
}
