// SPDX-License-Identifier: GPL-3.0-only
// Part-level test: sample-ordered pitch changes reach all five Rings models.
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
  state.chord = 4;
  state.strum = false;
  state.internal_exciter =
      model != rings::RESONATOR_MODEL_MODAL &&
      model != rings::RESONATOR_MODEL_FM_VOICE;
  const rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  float input[rings::kMaxBlockSize] = {};
  float block_out[rings::kMaxBlockSize] = {};
  float block_aux[rings::kMaxBlockSize] = {};
  input[0] = 0.8f;
  const rings::PitchEvent baseline_pitch[2] = {
      {0u, 81.0f}, {12u, 81.0f}};
  const rings::PitchEvent changed_pitch[2] = {
      {0u, 81.0f}, {12u, 93.0f}};
  const rings::StrumEvent initial_strum = {0u, 1u};

  for (uint32_t block = 0; block < 12u; ++block) {
    if (block == 0u &&
        (model == rings::RESONATOR_MODEL_MODAL ||
         model == rings::RESONATOR_MODEL_FM_VOICE)) {
      const rings::PitchEvent* events =
          event_path ? changed_pitch : baseline_pitch;
      const size_t count = 2u;
      assert(part.ProcessWithPitchEvents(
          state, patch, input, block_out, block_aux,
          rings::kMaxBlockSize, events, count));
    } else if (block == 0u) {
      const rings::PitchEvent* events =
          event_path ? changed_pitch : baseline_pitch;
      const size_t count = 2u;
      assert(part.ProcessWithPitchAndStrumEvents(
          state, patch, input, block_out, block_aux,
          rings::kMaxBlockSize, events, count, &initial_strum, 1u));
    } else {
      part.Process(state, patch, input, block_out, block_aux,
                   rings::kMaxBlockSize);
    }
    for (uint32_t i = 0; i < rings::kMaxBlockSize; ++i) {
      assert(std::isfinite(block_out[i]));
      assert(std::isfinite(block_aux[i]));
      out[block * rings::kMaxBlockSize + i] = block_out[i];
      aux[block * rings::kMaxBlockSize + i] = block_aux[i];
      input[i] = 0.0f;
    }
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
    render(model, false, baseline_out, baseline_aux);
    render(model, true, event_out, event_aux);
    // FMVoice's Part-level frequency setup differs from the cursor's
    // direct entry point by a few float-rounding bits; keep this tolerance
    // below 2e-8 while all other models remain bit-identical.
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
  std::puts("PASS: Part pitch events render through all five Rings models after a shared sample-zero note/strum");
  return 0;
}
