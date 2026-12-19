// SPDX-License-Identifier: GPL-3.0-only
// Generated-copy TEST instrumentation only; no production source is modified.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"

extern "C" uint16_t RingsHostStringRenderMask(int voice);
extern "C" float RingsHostStringRenderFrequency(int slot);

namespace {
const size_t kSamples = rings::kMaxBlockSize;

class Fixture {
 public:
  Fixture() {
    std::memset(storage_, 0, sizeof(storage_));
    part_ = new (storage_) rings::Part();
    part_->Init(reverb_buffer_);
  }
  ~Fixture() { part_->~Part(); }
  rings::Part* get() { return part_; }
 private:
  alignas(rings::Part) unsigned char storage_[sizeof(rings::Part)];
  rings::Part* part_;
  uint16_t reverb_buffer_[32768] = {};
};

void Require(bool ok, const char* message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\\n", message);
    std::exit(1);
  }
}

void Render(rings::Part* part, float tonic, float fm, int chord,
            float structure, float note = 60.0f) {
  rings::PerformanceState state = {};
  state.internal_exciter = false;
  state.note = note;
  state.tonic = tonic;
  state.fm = fm;
  state.chord = chord;
  state.strum = false;
  rings::Patch patch = {structure, 0.61f, 0.72f, 0.28f};
  float input[kSamples] = {};
  float out[kSamples] = {};
  float aux[kSamples] = {};
  part->Process(state, patch, input, out, aux, kSamples);
  for (size_t i = 0; i < kSamples; ++i) {
    Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
            "non-finite String-family output");
  }
}

uint16_t ExpectedMask(rings::ResonatorModel model, int polyphony, int voice) {
  if (model == rings::RESONATOR_MODEL_STRING) {
    return static_cast<uint16_t>(1u << voice);
  }
  uint16_t mask = 0;
  const int strings_per_voice = 8 / polyphony;
  for (int string = 0; string < strings_per_voice; ++string) {
    const int slot = voice + string * polyphony;
    mask |= static_cast<uint16_t>(1u << slot);
  }
  return mask;
}

void CheckMapping(rings::ResonatorModel model, int polyphony) {
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(model);
  part->set_polyphony(polyphony);
  Render(part, 0.0f, 0.0f, 4, 0.35f);

  uint16_t union_mask = 0;
  for (int voice = 0; voice < polyphony; ++voice) {
    const uint16_t actual = RingsHostStringRenderMask(voice);
    const uint16_t expected = ExpectedMask(model, polyphony, voice);
    Require(actual == expected, "per-voice String slot mask differs from pinned mapping");
    union_mask |= actual;
  }
  const uint16_t expected_union = model == rings::RESONATOR_MODEL_STRING
      ? static_cast<uint16_t>((1u << polyphony) - 1u)
      : 0xffu;
  Require(union_mask == expected_union,
          "active voices did not cover the expected String slots");

  for (int slot = 0; slot < 8; ++slot) {
    if (!(union_mask & static_cast<uint16_t>(1u << slot))) continue;
    const float frequency = RingsHostStringRenderFrequency(slot);
    Require(std::isfinite(frequency) && frequency > 0.0f,
            "a rendered String slot did not receive a finite positive frequency");
  }
}

void CheckSympatheticControls() {
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(rings::RESONATOR_MODEL_SYMPATHETIC_STRING);
  part->set_polyphony(2);
  Render(part, 0.0f, 0.0f, 4, 0.20f);
  float first[8];
  for (int i = 0; i < 8; ++i) first[i] = RingsHostStringRenderFrequency(i);

  // Structure changes the sympathetic interval distribution; tonic and FM
  // transpose the complete note set independently of the note-filter lag.
  Render(part, 2.0f, 1.25f, 4, 0.78f);
  int changed = 0;
  for (int i = 0; i < 8; ++i) {
    const float next = RingsHostStringRenderFrequency(i);
    Require(std::isfinite(next) && next > 0.0f,
            "Sympathetic control update produced invalid frequency");
    if (std::fabs(next - first[i]) > 1.0e-5f) ++changed;
  }
  Require(changed == 8, "Sympathetic structure/tonic/FM changes did not update all slot pitches");
}

void CheckQuantizedChordControl() {
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED);
  part->set_polyphony(4);
  Render(part, 0.0f, 0.0f, 2, 0.35f);
  float first[8];
  for (int i = 0; i < 8; ++i) first[i] = RingsHostStringRenderFrequency(i);

  Render(part, 0.0f, 0.0f, 8, 0.35f);
  int changed = 0;
  for (int i = 0; i < 8; ++i) {
    const float next = RingsHostStringRenderFrequency(i);
    Require(std::isfinite(next) && next > 0.0f,
            "Quantized Sympathetic chord update produced invalid frequency");
    if (std::fabs(next - first[i]) > 1.0e-5f) ++changed;
  }
  Require(changed > 0, "Quantized Sympathetic chord selection did not change slot pitches");
}
}  // namespace

int main() {
  const rings::ResonatorModel models[] = {
    rings::RESONATOR_MODEL_STRING,
    rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
    rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED
  };
  for (size_t m = 0; m < sizeof(models) / sizeof(models[0]); ++m) {
    for (int polyphony = 1; polyphony <= 4; polyphony *= 2) {
      CheckMapping(models[m], polyphony);
    }
  }
  CheckSympatheticControls();
  CheckQuantizedChordControl();
  std::printf("PASS: String, Sympathetic and Quantized Sympathetic mappings cover all eight slots at 1/2/4 voices; per-voice masks and live pitch controls verified.\\n");
  return 0;
}
