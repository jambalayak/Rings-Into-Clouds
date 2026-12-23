// SPDX-License-Identifier: GPL-3.0-only
// Per-lane reset isolation for the five retained Rings models.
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
  state.chord = 4;
  state.strum = strum;
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  float input[kSamples] = {};
  part->Process(state, patch, input, out, aux, kSamples);
  for (size_t i = 0; i < kSamples; ++i) {
    Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
            "non-finite output in lane reset test");
  }
}

void TestModel(rings::ResonatorModel model, const char* name) {
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(model);
  float out[kSamples], aux[kSamples];
  for (int voice = 0; voice < rings::kMaxPolyphony; ++voice) {
    Render(part, true, 48.0f + 5.0f * voice, out, aux);
  }

  double before[rings::kMaxPolyphony] = {};
  float feedback_before[rings::kMaxPolyphony][kSamples] = {};
  for (int voice = 0; voice < rings::kMaxPolyphony; ++voice) {
    before[voice] = part->HostVoiceTailStateSumSquares(voice);
    Require(std::isfinite(before[voice]) && before[voice] > 0.0,
            "each lane must contain measurable state before reset");
    part->HostCopySympatheticFeedback(voice, feedback_before[voice], kSamples);
  }

  Require(!part->ResetVoice(-1), "negative lane index accepted");
  Require(!part->ResetVoice(rings::kMaxPolyphony),
          "out-of-range lane index accepted");
  for (int voice = 0; voice < rings::kMaxPolyphony; ++voice) {
    Require(part->HostVoiceTailStateSumSquares(voice) == before[voice],
            "invalid reset request changed DSP state");
  }

  Require(part->ResetVoice(0), "valid lane reset rejected");
  Require(part->HostVoiceTailStateSumSquares(0) == 0.0,
          "reset lane retained measurable dynamic state");
  float feedback[kSamples] = {};
  part->HostCopySympatheticFeedback(0, feedback, kSamples);
  for (size_t sample = 0; sample < kSamples; ++sample) {
    Require(feedback[sample] == 0.0f,
            "reset lane retained sympathetic feedback scratch");
  }
  for (int voice = 1; voice < rings::kMaxPolyphony; ++voice) {
    Require(part->HostVoiceTailStateSumSquares(voice) == before[voice],
            "resetting one lane changed another lane's tail");
    float feedback_after[kSamples] = {};
    part->HostCopySympatheticFeedback(voice, feedback_after, kSamples);
    for (size_t sample = 0; sample < kSamples; ++sample) {
      Require(feedback_after[sample] == feedback_before[voice][sample],
              "resetting one lane changed another lane's sympathetic feedback");
    }
  }
  Require(part->ResetVoice(0), "repeated reset of same lane rejected");
  Require(part->HostVoiceTailStateSumSquares(0) == 0.0,
          "repeated lane reset was not idempotent");
  std::printf("PASS: %s lane reset clears only its own dynamic state\n", name);
}

void TestUnsupportedModelResetIsAtomic() {
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(rings::RESONATOR_MODEL_FM_VOICE);
  float out[kSamples], aux[kSamples];
  Render(part, true, 57.0f, out, aux);
  const double before = part->HostFMVoiceStateSumSquares(0);
  Require(std::isfinite(before) && before > 0.0,
          "FM Voice lane must contain state before unsupported reset");
  part->set_model(static_cast<rings::ResonatorModel>(99));
  Require(!part->ResetVoice(0),
          "unsupported model reset must be rejected");
  Require(part->HostFMVoiceStateSumSquares(0) == before,
          "rejected unsupported model reset changed FM Voice state");
  std::printf("PASS: unsupported model reset is an atomic no-op\n");
}
}

int main() {
  TestModel(rings::RESONATOR_MODEL_MODAL, "Modal");
  TestModel(rings::RESONATOR_MODEL_SYMPATHETIC_STRING, "Sympathetic String");
  TestModel(rings::RESONATOR_MODEL_STRING, "Inharmonic String");
  TestModel(rings::RESONATOR_MODEL_FM_VOICE, "FM Voice");
  TestModel(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
            "Quantized Sympathetic Strings");
  TestUnsupportedModelResetIsAtomic();
  return 0;
}
