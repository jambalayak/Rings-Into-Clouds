// SPDX-License-Identifier: GPL-3.0-only
// Part-level test: note events reach all three String-based Rings models.
#include <cassert>
#include <cmath>
#include <cstdio>
#include "rings/dsp/part.h"
#include "stmlib/utils/random.h"

static void render(rings::ResonatorModel model, bool event_path,
                   float* out, float* aux) {
  stmlib::Random::Seed(0x52494331u);
  rings::Part part;
  part.Init();
  part.set_model(model);
  part.set_polyphony(1);
  rings::PerformanceState state = {};
  state.note = 81.0f;
  state.tonic = 0.0f;
  state.fm = 0.0f;
  state.chord = 0;
  state.strum = false;
  state.internal_exciter = false;
  state.internal_strum = false;
  state.internal_note = false;
  const rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  float input[rings::kMaxBlockSize] = {};
  float block_out[rings::kMaxBlockSize] = {};
  float block_aux[rings::kMaxBlockSize] = {};
  input[0] = 0.8f;
  const rings::PitchEvent event = {12u, 93.0f};

  if (model == rings::RESONATOR_MODEL_FM_VOICE) {
    // Establish the same active voice before comparing a later in-block pitch
    // change; an unstruck Part has no active FMVoice input lane yet.
    float warm_in[rings::kMaxBlockSize] = {};
    float warm_out[rings::kMaxBlockSize] = {};
    float warm_aux[rings::kMaxBlockSize] = {};
    state.strum = true;
    part.Process(state, patch, warm_in, warm_out, warm_aux,
                 rings::kMaxBlockSize);
    state.strum = false;
  }

  for (uint32_t block = 0; block < 12u; ++block) {
    if (block == 0u && event_path) {
      assert(part.ProcessWithPitchEvents(
          state, patch, input, block_out, block_aux,
          rings::kMaxBlockSize, &event, 1u));
    } else {
      if (block > 0u && event_path) state.note = 93.0f;
      part.Process(state, patch, input, block_out, block_aux,
                   rings::kMaxBlockSize);
    }
    for (uint32_t i = 0; i < rings::kMaxBlockSize; ++i) {
      assert(std::isfinite(block_out[i]));
      assert(std::isfinite(block_aux[i]));
      out[block * rings::kMaxBlockSize + i] = block_out[i];
      aux[block * rings::kMaxBlockSize + i] = block_aux[i];
    }
    for (uint32_t i = 0; i < rings::kMaxBlockSize; ++i) input[i] = 0.0f;
  }
}

int main() {
  const rings::ResonatorModel models[] = {
      rings::RESONATOR_MODEL_MODAL,
      rings::RESONATOR_MODEL_FM_VOICE,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
      rings::RESONATOR_MODEL_STRING,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED};
  for (size_t model_index = 0;
       model_index < sizeof(models) / sizeof(models[0]); ++model_index) {
    const rings::ResonatorModel model = models[model_index];
    float baseline_out[12 * rings::kMaxBlockSize] = {};
    float baseline_aux[12 * rings::kMaxBlockSize] = {};
    float event_out[12 * rings::kMaxBlockSize] = {};
    float event_aux[12 * rings::kMaxBlockSize] = {};
    render(model, false,
           baseline_out, baseline_aux);
    render(model, true,
           event_out, event_aux);
    // FMVoice's separate event/no-event entry points may differ by a
    // sub-LSB float rounding amount; all other models remain bit-identical.
    const float pre_event_tolerance =
        model == rings::RESONATOR_MODEL_FM_VOICE ? 2.0e-8f : 0.0f;
    for (uint32_t i = 0; i < 12u; ++i) {
      if (std::fabs(event_out[i] - baseline_out[i]) > pre_event_tolerance ||
          std::fabs(event_aux[i] - baseline_aux[i]) > pre_event_tolerance) {
        std::fprintf(stderr,
            "pre-event mismatch model=%d sample=%u out %.9g/%.9g aux %.9g/%.9g\\n",
            static_cast<int>(model), i, event_out[i], baseline_out[i],
            event_aux[i], baseline_aux[i]);
        assert(false);
      }
    }
    bool differs = false;
    for (uint32_t i = 12u; i < 12u * rings::kMaxBlockSize; ++i) {
      differs = differs || std::fabs(event_out[i] - baseline_out[i]) > 1.0e-9f ||
                            std::fabs(event_aux[i] - baseline_aux[i]) > 1.0e-9f;
    }
    assert(differs);
  }
  std::puts("PASS: Part pitch events render through Modal and all three String-based models");
  return 0;
}
