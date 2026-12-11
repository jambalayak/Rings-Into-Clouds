// SPDX-License-Identifier: GPL-3.0-only
// Product-only Rings initialisation and selector contract.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"
#include "../firmware/cxx/rings_product_config.h"

namespace {
const size_t kSamples = rings::kMaxBlockSize;

class PartFixture {
 public:
  PartFixture() {
    std::memset(storage_, 0, sizeof(storage_));
    part_ = new (storage_) rings::Part();
  }
  ~PartFixture() { part_->~Part(); }
  rings::Part* get() { return part_; }
 private:
  alignas(rings::Part) unsigned char storage_[sizeof(rings::Part)];
  rings::Part* part_;
};

void Require(bool ok, const char* message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", message);
    std::exit(1);
  }
}

void TestSelectors() {
  for (uint32_t model = 0; model < RIC_RINGS_PRODUCT_MODEL_COUNT; ++model)
    Require(ric_rings_product_model_supported(model), "one of the five Rings models was rejected");
  Require(!ric_rings_product_model_supported(5u), "legacy String-and-Reverb model was accepted");
  Require(!ric_rings_product_model_supported(0xffffffffu), "out-of-range model was accepted");
  const uint32_t valid[] = {1u, 2u, 4u};
  for (size_t i = 0; i < sizeof(valid) / sizeof(valid[0]); ++i)
    Require(ric_rings_product_polyphony_supported(valid[i]), "valid Rings polyphony was rejected");
  Require(!ric_rings_product_polyphony_supported(0u), "zero polyphony was accepted");
  Require(!ric_rings_product_polyphony_supported(3u), "three-voice polyphony was accepted");
  Require(!ric_rings_product_polyphony_supported(8u), "eight-voice polyphony was accepted");
}

void TestNoReverbInitialisation() {
  const rings::ResonatorModel models[] = {
      rings::RESONATOR_MODEL_MODAL,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
      rings::RESONATOR_MODEL_STRING,
      rings::RESONATOR_MODEL_FM_VOICE,
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED
  };
  const int polyphonies[] = {1, 2, 4};
  for (size_t m = 0; m < sizeof(models) / sizeof(models[0]); ++m) {
    for (size_t p = 0; p < sizeof(polyphonies) / sizeof(polyphonies[0]); ++p) {
      PartFixture fixture;
      rings::Part* part = fixture.get();
      part->Init();
      part->set_model(models[m]);
      part->set_polyphony(polyphonies[p]);
      rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
      rings::PerformanceState state = {};
      state.internal_exciter = true;
      state.note = 60.0f;
      state.chord = 4;
      float input[kSamples] = {};
      float out[kSamples], aux[kSamples];
      for (unsigned block = 0; block < 8; ++block) {
        state.strum = block == 0 || block == 4;
        state.note = 60.0f + static_cast<float>(block) * 0.125f;
        part->Process(state, patch, input, out, aux, kSamples);
        for (size_t i = 0; i < kSamples; ++i)
          Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
                  "no-reverb product model produced a non-finite sample");
      }
    }
  }
}
}

int main() {
  TestSelectors();
  TestNoReverbInitialisation();
  std::puts("PASS: five product Rings models, 1/2/4 voices, no reverb buffer");
  return 0;
}
