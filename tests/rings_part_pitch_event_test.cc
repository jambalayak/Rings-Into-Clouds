// SPDX-License-Identifier: GPL-3.0-only
// Part-level test: sample-ordered pitch changes reach the validated Rings models.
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
  const rings::PitchEvent modal_baseline_pitch = {12u, 81.0f};
  const rings::PitchEvent modal_changed_pitch = {12u, 93.0f};
  const rings::StrumEvent initial_strum = {0u, 1u};

  for (uint32_t block = 0; block < 12u; ++block) {
    if (block == 0u &&
        (model == rings::RESONATOR_MODEL_MODAL ||
         model == rings::RESONATOR_MODEL_FM_VOICE)) {
      const bool modal = model == rings::RESONATOR_MODEL_MODAL;
      const rings::PitchEvent* events = modal
          ? (event_path ? &modal_changed_pitch : &modal_baseline_pitch)
          : (event_path ? changed_pitch : baseline_pitch);
      const size_t count = modal ? 1u : 2u;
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

static void TestPolyphonicPitchOnlyEvents() {
  const rings::ResonatorModel models[] = {
      rings::RESONATOR_MODEL_MODAL,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
      rings::RESONATOR_MODEL_STRING,
      rings::RESONATOR_MODEL_FM_VOICE,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED};
  const int polyphonies[] = {2, 4};
  const size_t offset = 17u;
  const rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  for (size_t m = 0; m < sizeof(models) / sizeof(models[0]); ++m) {
    for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
      rings::Part reference, event_part;
      reference.Init();
      event_part.Init();
      reference.set_model(models[m]);
      event_part.set_model(models[m]);
      reference.set_polyphony(polyphonies[p]);
      event_part.set_polyphony(polyphonies[p]);
      rings::PerformanceState state = {};
      state.note = 60.0f;
      state.chord = 4;
      float input[rings::kMaxBlockSize] = {};
      float reference_out[rings::kMaxBlockSize] = {};
      float reference_aux[rings::kMaxBlockSize] = {};
      float event_out[rings::kMaxBlockSize] = {};
      float event_aux[rings::kMaxBlockSize] = {};
      for (size_t i = 0; i < rings::kMaxBlockSize; ++i) {
        input[i] = 0.2f * std::sin(static_cast<float>(i) * 0.17f) +
                   0.1f * std::cos(static_cast<float>(i) * 0.071f);
      }
      const rings::PitchEvent event = {static_cast<uint16_t>(offset), 72.0f};
      stmlib::Random::Seed(0x52494331u);
      reference.Process(state, patch, input, reference_out,
                        reference_aux, rings::kMaxBlockSize);
      stmlib::Random::Seed(0x52494331u);
      assert(event_part.ProcessWithPitchEvents(
          state, patch, input, event_out, event_aux,
          rings::kMaxBlockSize, &event, 1u));
      bool differs = false;
      for (size_t i = 0; i < rings::kMaxBlockSize; ++i) {
        assert(std::isfinite(event_out[i]) && std::isfinite(event_aux[i]));
        if (i < offset) {
          assert(event_out[i] == reference_out[i]);
          assert(event_aux[i] == reference_aux[i]);
        } else {
          differs = differs ||
              std::fabs(event_out[i] - reference_out[i]) > 1.0e-9f ||
              std::fabs(event_aux[i] - reference_aux[i]) > 1.0e-9f;
        }
      }
      if (!differs) {
        std::fprintf(stderr,
            "polyphonic pitch event had no audible effect model=%d poly=%d\\n",
            static_cast<int>(models[m]), polyphonies[p]);
        assert(false);
      }
    }
  }
  std::puts("PASS: active-voice pitch-only events preserve pre-event continuity at 2/4 voices for all five Rings models");
}

static void TestPitchEventsAfterVoiceRotation() {
  const rings::ResonatorModel models[] = {
      rings::RESONATOR_MODEL_MODAL,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
      rings::RESONATOR_MODEL_STRING,
      rings::RESONATOR_MODEL_FM_VOICE,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED};
  const int polyphonies[] = {2, 4};
  const rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  const rings::PitchEvent event = {19u, 76.0f};
  for (size_t m = 0; m < sizeof(models) / sizeof(models[0]); ++m) {
    for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
      rings::Part reference, event_part;
      reference.Init();
      event_part.Init();
      reference.set_model(models[m]);
      event_part.set_model(models[m]);
      reference.set_polyphony(polyphonies[p]);
      event_part.set_polyphony(polyphonies[p]);
      rings::PerformanceState state = {};
      state.note = 60.0f;
      state.chord = 4;
      float input[rings::kMaxBlockSize] = {};
      float reference_out[rings::kMaxBlockSize] = {};
      float reference_aux[rings::kMaxBlockSize] = {};
      float event_out[rings::kMaxBlockSize] = {};
      float event_aux[rings::kMaxBlockSize] = {};
      input[0] = 0.7f;
      state.strum = true;
      stmlib::Random::Seed(0x52494331u);
      reference.Process(state, patch, input, reference_out,
                        reference_aux, rings::kMaxBlockSize);
      stmlib::Random::Seed(0x52494331u);
      event_part.Process(state, patch, input, event_out, event_aux,
                         rings::kMaxBlockSize);
      state.strum = false;
      for (size_t i = 0; i < rings::kMaxBlockSize; ++i) input[i] = 0.0f;
      const size_t offset = event.sample_offset;
      stmlib::Random::Seed(0x52494331u);
      reference.Process(state, patch, input, reference_out,
                        reference_aux, rings::kMaxBlockSize);
      stmlib::Random::Seed(0x52494331u);
      assert(event_part.ProcessWithPitchEvents(
          state, patch, input, event_out, event_aux,
          rings::kMaxBlockSize, &event, 1u));
      bool differs = false;
      for (size_t i = 0; i < rings::kMaxBlockSize; ++i) {
        assert(std::isfinite(event_out[i]) && std::isfinite(event_aux[i]));
        if (i < offset) {
          assert(event_out[i] == reference_out[i]);
          assert(event_aux[i] == reference_aux[i]);
        } else {
          differs = differs ||
              std::fabs(event_out[i] - reference_out[i]) > 1.0e-9f ||
              std::fabs(event_aux[i] - reference_aux[i]) > 1.0e-9f;
        }
      }
      if (!differs) {
        std::fprintf(stderr,
            "rotated-voice pitch event had no audible effect model=%d poly=%d\\n",
            static_cast<int>(models[m]), polyphonies[p]);
        assert(false);
      }
    }
  }
  std::puts("PASS: active-voice pitch events follow Rings voice rotation at 2/4 voices for all five models");
}

int main() {
  TestPitchEventsAfterVoiceRotation();
  TestPolyphonicPitchOnlyEvents();
  const rings::ResonatorModel models[] = {
      rings::RESONATOR_MODEL_MODAL,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
      rings::RESONATOR_MODEL_STRING,
      rings::RESONATOR_MODEL_FM_VOICE,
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
    for (uint32_t i = 0; i < 12u; ++i) {
      if (event_out[i] != baseline_out[i] ||
          event_aux[i] != baseline_aux[i]) {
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
  std::puts("PASS: Part pitch events render through Modal, FMVoice, and String Part models");
  return 0;
}
