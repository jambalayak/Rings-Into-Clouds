// SPDX-License-Identifier: GPL-3.0-only
// TEST-only per-voice dynamic-state coverage for all five product Rings models.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"

namespace {
const size_t kSamples = rings::kMaxBlockSize;

class Fixture {
 public:
  Fixture() {
    std::memset(storage_, 0, sizeof(storage_));
    part_ = new (storage_) rings::Part();
    part_->Init();
    part_->set_polyphony(rings::kMaxPolyphony);
  }
  ~Fixture() { part_->~Part(); }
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

void Render(rings::Part* part, bool strum, float note,
            float* out, float* aux) {
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = note;
  state.tonic = 0.0f;
  state.fm = 0.0f;
  state.chord = 4;
  state.strum = strum;
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  float input[kSamples] = {};
  part->Process(state, patch, input, out, aux, kSamples);
  for (size_t i = 0; i < kSamples; ++i) {
    Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
            "non-finite output during model tail-state probe");
  }
}

void TestModel(rings::ResonatorModel model, const char* name) {
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(model);
  float out[kSamples], aux[kSamples];

  // Four successive strums rotate through every lane at polyphony four.
  for (int voice = 0; voice < rings::kMaxPolyphony; ++voice) {
    Render(part, true, 48.0f + 5.0f * voice, out, aux);
  }

  double excited[rings::kMaxPolyphony] = {};
  for (int voice = 0; voice < rings::kMaxPolyphony; ++voice) {
    excited[voice] = part->HostVoiceTailStateSumSquares(voice);
    Require(std::isfinite(excited[voice]) && excited[voice] > 0.0,
            "a triggered voice has no measurable dynamic state");
    const bool string_model =
        model == rings::RESONATOR_MODEL_SYMPATHETIC_STRING ||
        model == rings::RESONATOR_MODEL_STRING ||
        model == rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED;
    if (string_model) {
      Require(part->HostVoicePendingExcitation(voice),
              "String-family trigger did not expose its pending Plucker burst");
    }
  }

  // Bypass must freeze DSP state, not falsely drain it.
  part->set_bypass(true);
  Render(part, false, 60.0f, out, aux);
  for (int voice = 0; voice < rings::kMaxPolyphony; ++voice) {
    Require(part->HostVoiceTailStateSumSquares(voice) == excited[voice],
            "bypass changed per-voice dynamic tail state");
  }

  // Resume full-block zero-input rendering and prove the metric observes
  // state progression. This deliberately does not choose a release threshold.
  part->set_bypass(false);
  for (int block = 0; block < 64; ++block) {
    Render(part, false, 60.0f, out, aux);
  }
  for (int voice = 0; voice < rings::kMaxPolyphony; ++voice) {
    const double advanced = part->HostVoiceTailStateSumSquares(voice);
    Require(std::isfinite(advanced) && advanced >= 0.0,
            "per-voice dynamic tail metric became invalid");
    Require(advanced != excited[voice],
            "zero-input full-block rendering did not advance voice state");
    Require(!part->HostVoicePendingExcitation(voice),
            "Plucker burst counter did not expire during zero-input rendering");
  }

  std::printf("PASS: %s: all four lanes expose finite dynamic tail state; bypass froze it; zero-input blocks advanced it\n", name);
}
}

int main() {
  TestModel(rings::RESONATOR_MODEL_MODAL, "Modal");
  TestModel(rings::RESONATOR_MODEL_SYMPATHETIC_STRING, "Sympathetic String");
  TestModel(rings::RESONATOR_MODEL_STRING, "Inharmonic String");
  TestModel(rings::RESONATOR_MODEL_FM_VOICE, "FM Voice");
  TestModel(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
            "Quantized Sympathetic Strings");
  return 0;
}
