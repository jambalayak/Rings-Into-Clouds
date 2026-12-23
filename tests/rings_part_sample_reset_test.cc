// SPDX-License-Identifier: GPL-3.0-only
// Mid-block stolen-lane reset integration through the production Part renderer.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"
#include "rings_lane_command_cursor.h"
#include "stmlib/utils/random.h"

namespace {
const size_t N = rings::kMaxBlockSize;
using ric::rings_event::LaneCommandSchedule;
using ric::rings_event::VoiceCommand;

class Fixture {
 public:
  Fixture() {
    std::memset(storage_, 0, sizeof(storage_));
    part_ = new (storage_) rings::Part();
    part_->Init();
    part_->set_polyphony(2);
  }
  ~Fixture() { part_->~Part(); }
  rings::Part* get() { return part_; }
 private:
  alignas(rings::Part) unsigned char storage_[sizeof(rings::Part)];
  rings::Part* part_;
};

void Require(bool ok, const char* why) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", why);
    std::exit(1);
  }
}

VoiceCommand Command(uint16_t offset, uint16_t owner, uint8_t kind,
                     uint8_t voice, uint8_t note, bool reset = false) {
  VoiceCommand command = {};
  command.sample_offset = offset;
  command.owner_id = owner;
  command.kind = kind;
  command.source = RIC_RINGS_NOTE_SOURCE_MIDI;
  command.voice = voice;
  command.note = note;
  command.velocity = kind == ric::rings_event::kVoiceCommandNoteOff
      ? 0u : 100u;
  command.batch_index = 0u;
  command.batch_count = 1u;
  command.batch_kind = ric::rings_event::kVoiceBatchNoteGroup;
  command.reset_before_note_on = reset ? 1u : 0u;
  return command;
}

LaneCommandSchedule Schedule(const VoiceCommand* commands, size_t count) {
  LaneCommandSchedule schedule = {};
  Require(ric::rings_event::BuildLaneCommandSchedule(
              2u, commands, count, &schedule),
          "could not build owner schedule");
  return schedule;
}

void FillInput(float* input) {
  for (size_t i = 0; i < N; ++i)
    input[i] = 0.035f * std::sin(static_cast<float>(i) * 0.137f);
}

rings::PerformanceState Performance() {
  rings::PerformanceState state = {};
  state.internal_exciter = true;
  state.tonic = 48.0f;
  state.chord = 4;
  return state;
}

rings::Patch Patch() {
  return rings::Patch{0.43f, 0.61f, 0.72f, 0.28f};
}

void Render(rings::Part* part, const LaneCommandSchedule& schedule,
            const float* input, float* out, float* aux) {
  std::memset(out, 0, sizeof(float) * N);
  std::memset(aux, 0, sizeof(float) * N);
  rings::PerformanceState state = Performance();
  rings::Patch patch = Patch();
  stmlib::Random::Seed(0x6a09e667u);
  Require(part->ProcessWithVoiceCommands(
              state, patch, input, out, aux, N, schedule),
          "valid sample-reset owner schedule was rejected");
  for (size_t i = 0; i < N; ++i)
    Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
            "sample-reset Part render produced non-finite mixed output");
}

void CopyLane(rings::Part* part, int voice, float* out, float* aux) {
  part->HostCopyOwnerVoiceOutput(voice, out, aux, N);
}

void TestModel(rings::ResonatorModel model, const char* name) {
  Fixture stolen_fixture, control_fixture;
  rings::Part* stolen = stolen_fixture.get();
  rings::Part* control = control_fixture.get();
  stolen->set_model(model);
  control->set_model(model);

  float input[N], mix_out[N], mix_aux[N];
  FillInput(input);
  VoiceCommand initial[] = {
    Command(0u, 600u, ric::rings_event::kVoiceCommandNoteOn, 0u, 12u),
    Command(0u, 601u, ric::rings_event::kVoiceCommandNoteOn, 1u, 19u)
  };
  LaneCommandSchedule initial_schedule = Schedule(initial, 2u);
  Render(stolen, initial_schedule, input, mix_out, mix_aux);
  Render(control, initial_schedule, input, mix_out, mix_aux);

  // Let both old Plucker bursts drain completely before the steal. The new
  // lane-zero burst must not consume or shift lane one's random stream.
  LaneCommandSchedule empty_schedule = Schedule(NULL, 0u);
  for (int block = 0; block < 3; ++block) {
    Render(stolen, empty_schedule, input, mix_out, mix_aux);
    Render(control, empty_schedule, input, mix_out, mix_aux);
  }

  const size_t reset_sample = 19u;
  VoiceCommand steal = Command(
      static_cast<uint16_t>(reset_sample), 602u,
      ric::rings_event::kVoiceCommandNoteOn, 0u, 24u, true);
  LaneCommandSchedule steal_schedule = Schedule(&steal, 1u);
  Render(stolen, steal_schedule, input, mix_out, mix_aux);
  Render(control, empty_schedule, input, mix_out, mix_aux);

  float stolen0[N], stolen0_aux[N], control0[N], control0_aux[N];
  float stolen1[N], stolen1_aux[N], control1[N], control1_aux[N];
  CopyLane(stolen, 0, stolen0, stolen0_aux);
  CopyLane(control, 0, control0, control0_aux);
  CopyLane(stolen, 1, stolen1, stolen1_aux);
  CopyLane(control, 1, control1, control1_aux);

  // The old owner must render exactly as before up to (but not including)
  // the reset sample. Closing its gate at block start would fail this check.
  for (size_t i = 0; i < reset_sample; ++i) {
    Require(stolen0[i] == control0[i] &&
                stolen0_aux[i] == control0_aux[i],
            "stolen lane changed audio before its reset sample");
  }

  // A reset of lane zero must not change lane one's complete block, including
  // its resonator tail and any shared-RNG consumption by lane zero.
  for (size_t i = 0; i < N; ++i) {
    Require(stolen1[i] == control1[i] &&
                stolen1_aux[i] == control1_aux[i],
            "resetting one lane changed the other lane's output");
  }

  bool changed_after = false;
  for (size_t i = reset_sample; i < N; ++i) {
    changed_after = changed_after ||
        stolen0[i] != control0[i] || stolen0_aux[i] != control0_aux[i];
  }
  Require(changed_after,
          "sample-positioned reset did not replace the old lane history");
  Require(stolen->HostOwnerId(0) == 602u &&
              stolen->HostOwnerActive(0),
          "new owner was not assigned to the reset lane");
  Require(stolen->HostOwnerId(1) == 601u &&
              stolen->HostOwnerActive(1),
          "reset changed the other lane's owner");
  Require(stolen->HostOwnerResetCount(0) == 1u &&
              stolen->HostOwnerResetCount(1) == 0u,
          "reset diagnostics did not identify exactly the stolen lane");

  // A reset marker on NOTE_OFF is malformed and must be rejected before
  // outputs, owner mirrors, or DSP histories are touched.
  VoiceCommand malformed[] = {
    Command(0u, 603u, ric::rings_event::kVoiceCommandNoteOn, 0u, 24u, true),
    Command(10u, 604u, ric::rings_event::kVoiceCommandNoteOn, 0u, 26u, true)
  };
  LaneCommandSchedule malformed_schedule = Schedule(malformed, 2u);
  const double lane0_state = stolen->HostVoiceTailStateSumSquares(0);
  const double lane1_state = stolen->HostVoiceTailStateSumSquares(1);
  for (size_t i = 0; i < N; ++i) mix_out[i] = 17.0f, mix_aux[i] = -19.0f;
  rings::PerformanceState state = Performance();
  rings::Patch patch = Patch();
  Require(!stolen->ProcessWithVoiceCommands(
              state, patch, input, mix_out, mix_aux, N, malformed_schedule),
          "duplicate same-lane reset markers were accepted");
  for (size_t i = 0; i < N; ++i)
    Require(mix_out[i] == 17.0f && mix_aux[i] == -19.0f,
            "rejected reset marker modified output buffers");
  Require(stolen->HostOwnerId(0) == 602u &&
              stolen->HostVoiceTailStateSumSquares(0) == lane0_state &&
              stolen->HostVoiceTailStateSumSquares(1) == lane1_state,
          "rejected reset marker changed owner or DSP state");

  std::printf("PASS: %s sample-positioned lane reset preserves prefix and other lanes\n",
              name);
}
}

int main() {
  TestModel(rings::RESONATOR_MODEL_MODAL, "Modal");
  TestModel(rings::RESONATOR_MODEL_FM_VOICE, "FM Voice");
  TestModel(rings::RESONATOR_MODEL_STRING, "Inharmonic String");
  TestModel(rings::RESONATOR_MODEL_SYMPATHETIC_STRING, "Sympathetic String");
  TestModel(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
            "Quantized Sympathetic Strings");
  return 0;
}
