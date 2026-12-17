// SPDX-License-Identifier: GPL-3.0-only
// One-voice Part-level routing for sample-positioned FMVoice and Plucker events.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"
#include "stmlib/utils/random.h"

namespace {
const size_t kBlock = rings::kMaxBlockSize;
const size_t kReverbWords = 32768;
void Require(bool ok, const char* why) {
  if (!ok) { std::fprintf(stderr, "FAIL: %s\n", why); std::exit(1); }
}
class Fixture {
 public:
  Fixture() { std::memset(storage_, 0, sizeof(storage_)); part_ = new (storage_) rings::Part(); }
  ~Fixture() { part_->~Part(); }
  rings::Part* get() { return part_; }
 private:
  alignas(rings::Part) unsigned char storage_[sizeof(rings::Part)];
  rings::Part* part_;
};
void RunModel(rings::ResonatorModel model, const char* label) {
  Fixture part;
  uint16_t reverb[kReverbWords] = {};
  part.get()->Init(reverb);
  part.get()->set_model(model);
  part.get()->set_polyphony(1);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  float input[kBlock] = {}, out[kBlock], aux[kBlock];
  rings::StrumEvent event = {17, 1};
  stmlib::Random::Seed(0x12345678u);
  Require(part.get()->ProcessWithStrumEvents(
      state, patch, input, out, aux, kBlock, &event, 1),
      "single-voice Part rejected delayed FMVoice/Plucker event");
  bool response = false;
  for (size_t i = 0; i < kBlock; ++i) {
    Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
            "single-voice Part event produced non-finite output");
    if (i < event.sample_offset) {
      Require(out[i] == 0.0f && aux[i] == 0.0f,
              "single-voice Part event excited audio before its sample offset");
    } else {
      response = response || std::fabs(out[i]) > 1.0e-10f ||
                 std::fabs(aux[i]) > 1.0e-10f;
    }
  }
  Require(response, label);
}

void RunUnsupportedModel(rings::ResonatorModel model, const char* label) {
  Fixture part;
  uint16_t reverb[kReverbWords] = {};
  part.get()->Init(reverb);
  part.get()->set_model(model);
  part.get()->set_polyphony(1);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  float input[kBlock] = {}, out[kBlock], aux[kBlock];
  for (size_t i = 0; i < kBlock; ++i) {
    out[i] = 0.125f;
    aux[i] = -0.25f;
  }
  rings::StrumEvent event = {2, 1};
  Require(!part.get()->ProcessWithStrumEvents(
      state, patch, input, out, aux, kBlock, &event, 1), label);
  for (size_t i = 0; i < kBlock; ++i) {
    Require(out[i] == 0.125f && aux[i] == -0.25f,
            "unsupported model changed output before rejecting its event");
  }
}

void RunTwoEvents(rings::ResonatorModel model, const char* label,
                  bool expect_post_event_difference) {
  Fixture two_events, one_event;
  uint16_t reverb_a[kReverbWords] = {}, reverb_b[kReverbWords] = {};
  two_events.get()->Init(reverb_a);
  one_event.get()->Init(reverb_b);
  two_events.get()->set_model(model);
  one_event.get()->set_model(model);
  two_events.get()->set_polyphony(1);
  one_event.get()->set_polyphony(1);
  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.note = 60.0f;
  state.chord = 4;
  float input[kBlock] = {}, out_two[kBlock], aux_two[kBlock];
  float out_one[kBlock], aux_one[kBlock];
  const uint16_t second_offset = static_cast<uint16_t>(kBlock - 8);
  rings::StrumEvent events[2] = {{2, 1}, {second_offset, 2}};
  rings::StrumEvent first = {2, 1};
  stmlib::Random::Seed(0x24681357u);
  Require(two_events.get()->ProcessWithStrumEvents(
      state, patch, input, out_two, aux_two, kBlock, events, 2),
      "single-voice Part rejected two ordered sample events");
  stmlib::Random::Seed(0x24681357u);
  Require(one_event.get()->ProcessWithStrumEvents(
      state, patch, input, out_one, aux_one, kBlock, &first, 1),
      "single-voice Part rejected reference event");
  bool changed_after_second = false;
  for (size_t i = 0; i < kBlock; ++i) {
    Require(std::isfinite(out_two[i]) && std::isfinite(aux_two[i]),
            "two-event Part render produced non-finite output");
    if (i < events[1].sample_offset) {
      Require(std::fabs(out_two[i] - out_one[i]) <= 1.0e-7f &&
              std::fabs(aux_two[i] - aux_one[i]) <= 1.0e-7f,
              "second event changed samples before its offset");
    } else {
      changed_after_second = changed_after_second ||
          std::fabs(out_two[i] - out_one[i]) > 1.0e-7f ||
          std::fabs(aux_two[i] - aux_one[i]) > 1.0e-7f;
    }
  }
  if (expect_post_event_difference) Require(changed_after_second, label);
}
}
int main() {
  RunModel(rings::RESONATOR_MODEL_FM_VOICE,
           "FMVoice Part event produced no post-offset response");
  RunModel(rings::RESONATOR_MODEL_STRING,
           "Plucker Part event produced no post-offset response");
  RunTwoEvents(rings::RESONATOR_MODEL_FM_VOICE,
               "FMVoice Part ignored its second sample event", true);
  // Both Part-level Plucker triggers carry the same note and parameters;
  // retriggering an active noise burst need not change samples in this block.
  // The dedicated Plucker cursor test exercises distinct event parameters.
  RunTwoEvents(rings::RESONATOR_MODEL_STRING,
               "Plucker Part ignored its second sample event", false);
  RunUnsupportedModel(rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
                     "sympathetic-string Part accepted an unsupported event");
  RunUnsupportedModel(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
                     "quantized sympathetic-string Part accepted an unsupported event");
  std::puts("One-voice Rings Part FMVoice/Plucker sample-event tests: PASS");
  return 0;
}
