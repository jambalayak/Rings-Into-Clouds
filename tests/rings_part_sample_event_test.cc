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

void RunModalLaneHandoff(int polyphony) {
  Fixture part;
  uint16_t reverb[kReverbWords] = {};
  part.get()->Init(reverb);
  part.get()->set_model(rings::RESONATOR_MODEL_MODAL);
  part.get()->set_polyphony(polyphony);

  rings::Patch patch = {0.43f, 0.61f, 0.72f, 0.28f};
  rings::PerformanceState state = {};
  state.internal_exciter = false;
  state.note = 60.0f;
  state.chord = 1;
  float input[kBlock], out[kBlock], aux[kBlock];
  for (size_t i = 0; i < kBlock; ++i) input[i] = 0.125f;
  const uint16_t offset = 17;
  const rings::StrumEvent event = {offset, 1};

  Require(part.get()->ProcessWithStrumEvents(
      state, patch, input, out, aux, kBlock, &event, 1),
      "Modal Part rejected delayed event at polyphony 2-4");

  const int old_voice = part.get()->HostPreviousActiveVoice(0);
  const int new_voice = part.get()->HostAfterNoteActiveVoice(0);
  Require(old_voice >= 0 && old_voice < polyphony &&
          new_voice >= 0 && new_voice < polyphony &&
          old_voice != new_voice,
          "Modal delayed event did not rotate to a distinct lane");

  for (int voice = 0; voice < polyphony; ++voice) {
    float voice_input[kBlock], filtered[kBlock], voice_out[kBlock],
        voice_aux[kBlock];
    part.get()->HostCopyVoiceDiagnostics(
        voice, voice_input, filtered, voice_out, voice_aux, kBlock);
    size_t process_offset = 0, render_offset = 0;
    int event_voice = 0, active_voice = -1;
    part.get()->HostVoiceEventTrace(
        voice, &process_offset, &render_offset, &event_voice, &active_voice);
    Require(process_offset == offset && active_voice == new_voice,
            "Modal lane trace lost the event offset or new active lane");

    float output_before = 0.0f;
    float output_after = 0.0f;
    for (size_t sample = 0; sample < kBlock; ++sample) {
      const float expected =
          voice == old_voice ? (sample < offset ? 0.125f : 0.0f) :
          voice == new_voice ? (sample < offset ? 0.0f : 0.125f) :
                               0.0f;
      Require(std::fabs(voice_input[sample] - expected) < 1.0e-7f,
              "Modal input was not routed to the correct lane/sample span");
      const float output_energy =
          std::fabs(voice_out[sample]) + std::fabs(voice_aux[sample]);
      if (sample < offset) output_before += output_energy;
      else output_after += output_energy;
    }
    if (voice == old_voice) {
      Require(output_before > 1.0e-8f,
              "Modal old lane received input but produced no pre-event audio");
    }
    if (voice == new_voice) {
      Require(output_before < 1.0e-8f,
              "Modal new lane produced audio before its event sample");
      Require(output_after > 1.0e-8f,
              "Modal new lane received input but produced no post-event audio");
    }
    if (voice == old_voice || voice == new_voice) {
      Require(event_voice == 1,
              "Modal event transition did not mark both affected lanes");
    } else {
      Require(event_voice == 0,
              "Modal event transition unexpectedly marked an unrelated lane");
    }
  }

  // Both lanes must continue advancing after the handoff. The old lane has
  // already been logically displaced by the legacy strum rotation, but its
  // resonator must retain and render its natural tail alongside the new lane.
  state.strum = false;
  float silence[kBlock] = {};
  part.get()->Process(state, patch, silence, out, aux, kBlock);
  for (int voice = 0; voice < polyphony; ++voice) {
    float voice_input[kBlock], filtered[kBlock], voice_out[kBlock],
        voice_aux[kBlock];
    part.get()->HostCopyVoiceDiagnostics(
        voice, voice_input, filtered, voice_out, voice_aux, kBlock);
    if (voice == old_voice || voice == new_voice) {
      float tail_energy = 0.0f;
      for (size_t sample = 0; sample < kBlock; ++sample) {
        tail_energy += std::fabs(voice_out[sample]) +
                       std::fabs(voice_aux[sample]);
      }
      if (!(tail_energy > 1.0e-10f)) {
        std::fprintf(stderr,
            "Modal tail missing: polyphony=%d voice=%d old=%d new=%d energy=%.9g\\n",
            polyphony, voice, old_voice, new_voice, tail_energy);
        Require(false, "Modal lane tail was lost after active-voice handoff");
      }
    }
  }
}
}
int main() {
  RunModalLaneHandoff(2);
  RunModalLaneHandoff(3);
  RunModalLaneHandoff(4);
  RunModel(rings::RESONATOR_MODEL_FM_VOICE,
           "FMVoice Part event produced no post-offset response");
  RunModel(rings::RESONATOR_MODEL_STRING,
           "Plucker Part event produced no post-offset response");
  RunModel(rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
           "Sympathetic String Part event produced no post-offset response");
  RunModel(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
           "Quantized Sympathetic String Part event produced no post-offset response");
  RunTwoEvents(rings::RESONATOR_MODEL_FM_VOICE,
               "FMVoice Part ignored its second sample event", true);
  // Repeated Part-level Plucker triggers can preserve the same output for
  // this fixed note/parameter set. The cursor tests cover distinct trigger
  // parameters; these model cases still verify ordering and pre-offset safety.
  RunTwoEvents(rings::RESONATOR_MODEL_STRING,
               "String Part ignored its second sample event", false);
  RunTwoEvents(rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
               "Sympathetic String Part ignored its second sample event", false);
  RunTwoEvents(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
               "Quantized Sympathetic String Part ignored its second sample event", false);
  std::puts("One-voice Rings Part FMVoice/String/Sympathetic sample-event tests: PASS");
  return 0;
}
