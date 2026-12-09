// SPDX-License-Identifier: GPL-3.0-only
// Host harness against the repository-pinned upstream Rings C++ sources.
// This is the legacy reference fixture; offset-aware assertions are added
// when the additive Part API is implemented. No firmware/audio-path wiring.
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"
#include "rings/dsp/dsp.h"

namespace {

const size_t kSamples = rings::kMaxBlockSize;
const size_t kReverbWords = 32768;

void Require(bool condition, const char* message) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

void FillInput(float* input, size_t size, unsigned block) {
  for (size_t i = 0; i < size; ++i) {
    const unsigned phase = static_cast<unsigned>(i) + block * 7u;
    input[i] = 0.08f * std::sin(static_cast<float>(phase) * 0.17f);
  }
}

void Compare(const float* a, const float* b, size_t size, const char* label) {
  for (size_t i = 0; i < size; ++i) {
    Require(std::isfinite(a[i]) && std::isfinite(b[i]), label);
    Require(a[i] == b[i], label);
  }
}

void TestPinnedLegacyReference(rings::ResonatorModel model, int polyphony) {
  rings::Part reference;
  rings::Part candidate;
  uint16_t reference_reverb[kReverbWords] = {};
  uint16_t candidate_reverb[kReverbWords] = {};
  reference.Init(reference_reverb);
  candidate.Init(candidate_reverb);
  reference.set_model(model);
  candidate.set_model(model);
  reference.set_polyphony(polyphony);
  candidate.set_polyphony(polyphony);

  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 60.0f;
  state.tonic = 0.0f;
  state.fm = 0.0f;
  state.chord = 4;

  float input[kSamples];
  float reference_out[kSamples], reference_aux[kSamples];
  float candidate_out[kSamples], candidate_aux[kSamples];

  for (unsigned block = 0; block < 12; ++block) {
    FillInput(input, kSamples, block);
    state.note = 60.0f + static_cast<float>(block) * 0.125f;
    state.strum = (block == 0 || block == 5 || block == 9);
    reference.Process(state, patch, input, reference_out, reference_aux, kSamples);
    candidate.Process(state, patch, input, candidate_out, candidate_aux, kSamples);
    Compare(reference_out, candidate_out, kSamples, "legacy output reference mismatch");
    Compare(reference_aux, candidate_aux, kSamples, "legacy aux reference mismatch");
  }
}

void TestLegacyBypass() {
  rings::Part part;
  uint16_t reverb[kReverbWords] = {};
  part.Init(reverb);
  part.set_bypass(true);
  rings::Patch patch = {0.5f, 0.5f, 0.5f, 0.5f};
  rings::PerformanceState state = {};
  float input[kSamples], out[kSamples], aux[kSamples];
  FillInput(input, kSamples, 3);
  part.Process(state, patch, input, out, aux, kSamples);
  Compare(input, out, kSamples, "legacy bypass output is not an exact input copy");
  Compare(input, aux, kSamples, "legacy bypass aux is not an exact input copy");
}

}  // namespace

int main() {
  const rings::ResonatorModel models[] = {
      rings::RESONATOR_MODEL_MODAL,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
      rings::RESONATOR_MODEL_STRING,
      rings::RESONATOR_MODEL_FM_VOICE,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
  };
  const int polyphonies[] = {1, 2, 4};
  for (size_t m = 0; m < sizeof(models) / sizeof(models[0]); ++m) {
    for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
      TestPinnedLegacyReference(models[m], polyphonies[p]);
    }
  }
  TestLegacyBypass();
  std::puts("Pinned Rings legacy reference harness: PASS");
  return 0;
}
