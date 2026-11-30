/* SPDX-License-Identifier: GPL-3.0-only
 * Host lifecycle smoke test for the real pinned Rings and Clouds DSP objects.
 * This is not an audio-quality test and does not attach the DSP to the FM-1 ISR.
 */
#include <cmath>
#include <cstdio>
#include <cstring>
#include "rings_clouds_abi.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/dsp.h"
#include "clouds/dsp/frame.h"
#include "clouds/dsp/fx/diffuser.h"

static const uint32_t kTestFrames = 24u; /* pinned Rings kMaxBlockSize */

static int finite_block(const float *samples, unsigned n) {
    for (unsigned i = 0; i < n; ++i)
        if (!std::isfinite(samples[i])) return 0;
    return 1;
}

int main() {
    std::fprintf(stderr, "lifecycle: isolated diffuser\n"); std::fflush(stderr);
    clouds::Diffuser isolated_diffuser;
    float isolated_delay[2048] = {};
    clouds::FloatFrame isolated_block[32] = {};
    isolated_diffuser.Init(isolated_delay);
    isolated_diffuser.set_amount(0.5f);
    isolated_diffuser.Process(isolated_block, 32u);
    for (unsigned i = 0; i < 32u; ++i)
        if (!std::isfinite(isolated_block[i].l) ||
            !std::isfinite(isolated_block[i].r)) return 9;

    std::fprintf(stderr, "lifecycle: construct\n"); std::fflush(stderr);
    if (ric_dsp_construct() != 0 || ric_dsp_construct() != 0) return 1;
    std::fprintf(stderr, "lifecycle: invalid init\n"); std::fflush(stderr);
    if (ric_dsp_init(0u, 1000u) == 0) return 2;
    std::fprintf(stderr, "lifecycle: valid init\n"); std::fflush(stderr);
    if (ric_dsp_init(48000u, 1000u) != 0) return 3;
    std::fprintf(stderr, "lifecycle: Rings ready\n"); std::fflush(stderr);

    rings::PerformanceState performance = {};
    performance.tonic = 60.0f;
    performance.note = 60.0f;
    performance.chord = 0;
    float excitation[rings::kMaxBlockSize] = {};
    float out[rings::kMaxBlockSize] = {};
    float aux[rings::kMaxBlockSize] = {};

    for (uint8_t model = 0; model < RIC_RINGS_MODEL_COUNT; ++model) {
        std::fprintf(stderr, "lifecycle: Rings model %u\n", (unsigned)model); std::fflush(stderr);
        ric_rings_project_state_t state = {0.5f, 0.6f, 0.4f, 0.3f, model, 4u, 0u};
        if (ric_rings_set_project_state(&state) != 0) return 4;
        ric_rings_strummer_process(excitation, kTestFrames, &performance);
        ric_rings_process(&performance, 0, excitation, out, aux, kTestFrames);
        if (!finite_block(out, kTestFrames) || !finite_block(aux, kTestFrames)) return 5;
    }

    std::fprintf(stderr, "lifecycle: Clouds params\n"); std::fflush(stderr);
    ric_clouds_params_t params = {
        0.5f, 0.5f, 0.0f, 0.5f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f, 0u
    };
    ric_clouds_options_t options = {RIC_CLOUDS_MODE_GRANULAR, 0u};
    if (ric_clouds_set_params(&params) != 0 ||
        ric_clouds_set_options(&options) != 0) return 6;
    int16_t cloud_in[64] = {};
    int16_t cloud_out[64] = {};
    for (uint32_t i = 0; i < 64u; ++i)
        cloud_in[i] = (int16_t)(((int32_t)(i & 15u) - 8) * 1200);
    for (uint32_t mode = 0; mode < RIC_CLOUDS_MODE_COUNT; ++mode) {
        std::fprintf(stderr, "lifecycle: Clouds mode %u\n", (unsigned)mode); std::fflush(stderr);
        options.mode = mode;
        if (ric_clouds_set_options(&options) != 0) return 7;
        /* Spectral mode needs 1024 samples to complete its first STFT hop.
         * Run enough 32-frame blocks to execute the FFT/overlap-add path, not
         * merely initialise the phase vocoder. Other modes get two blocks. */
        const uint32_t blocks = mode == RIC_CLOUDS_MODE_SPECTRAL ? 40u : 2u;
        for (uint32_t block = 0; block < blocks; ++block) {
            /* Mirrors the required main-loop preparation boundary. */
            ric_clouds_prepare();
            ric_clouds_process(cloud_in, cloud_out, 32u);
        }
    }

    /* Exercise the non-spectral reinitialisation path after spectral mode. */
    options.mode = RIC_CLOUDS_MODE_GRANULAR;
    if (ric_clouds_set_options(&options) != 0) return 8;
    ric_clouds_prepare();
    ric_clouds_process(cloud_in, cloud_out, 32u);
    ric_clouds_prepare();
    ric_clouds_process(cloud_in, cloud_out, 32u);

    puts("PASS: linked Rings/Clouds DSP construct, init, five-model processing, and Clouds mode processing");
    return 0;
}
