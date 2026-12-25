// SPDX-License-Identifier: GPL-3.0-only
// Production Part owner/lane routing across the five retained Rings models.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "rings/dsp/part.h"
#include "rings/dsp/performance_state.h"
#include "rings/dsp/patch.h"
#include "rings_lane_command_dispatch.h"
#include "rings_lane_command_cursor.h"

namespace {
const size_t kSamples = rings::kMaxBlockSize;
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

void Require(bool ok, const char* message) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", message);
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
  command.batch_kind = kind == ric::rings_event::kVoiceCommandStrum
      ? ric::rings_event::kVoiceBatchStrum
      : ric::rings_event::kVoiceBatchNoteGroup;
  command.reset_before_note_on = reset ? 1u : 0u;
  return command;
}

LaneCommandSchedule Schedule(const VoiceCommand* commands, size_t count) {
  LaneCommandSchedule schedule = {};
  Require(ric::rings_event::BuildLaneCommandSchedule(
              2u, commands, count, &schedule),
          "could not build valid owner command schedule");
  ric::rings_event::LaneCommandCursor cursor = {};
  if (!ric::rings_event::InitLaneCommandCursor(
          &schedule, static_cast<uint16_t>(kSamples), &cursor)) {
    std::fprintf(stderr, "cursor init diagnostic: poly=%u ordered=%u global=%u lanes=%u,%u\\n",
        static_cast<unsigned>(schedule.polyphony),
        static_cast<unsigned>(schedule.ordered_count),
        static_cast<unsigned>(schedule.global_count),
        static_cast<unsigned>(schedule.lane_counts[0]),
        static_cast<unsigned>(schedule.lane_counts[1]));
    for (uint8_t i = 0; i < schedule.ordered_count; ++i) {
      const VoiceCommand& x = schedule.ordered[i];
      std::fprintf(stderr, "cmd %u off=%u kind=%u owner=%u source=%u voice=%u note=%u vel=%u bi=%u bc=%u bk=%u reset=%u\\n",
          static_cast<unsigned>(i), static_cast<unsigned>(x.sample_offset),
          static_cast<unsigned>(x.kind), static_cast<unsigned>(x.owner_id),
          static_cast<unsigned>(x.source), static_cast<unsigned>(x.voice),
          static_cast<unsigned>(x.note), static_cast<unsigned>(x.velocity),
          static_cast<unsigned>(x.batch_index), static_cast<unsigned>(x.batch_count),
          static_cast<unsigned>(x.batch_kind),
          static_cast<unsigned>(x.reset_before_note_on));
    }
  }
  return schedule;
}

void FillInput(float* input) {
  for (size_t i = 0; i < kSamples; ++i) {
    input[i] = 0.035f * std::sin(static_cast<float>(i) * 0.137f);
  }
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

void RenderWithState(rings::Part* part, const LaneCommandSchedule& schedule,
                      const float* input, float* out, float* aux,
                      const rings::PerformanceState& state,
                      const rings::Patch& patch) {
  std::memset(out, 0, sizeof(float) * kSamples);
  std::memset(aux, 0, sizeof(float) * kSamples);
  if (!part->ProcessWithVoiceCommands(
          state, patch, input, out, aux, kSamples, schedule)) {
    std::fprintf(stderr, "owner renderer error code: %u\\n",
                 static_cast<unsigned>(part->HostOwnerRendererError()));
    Require(false, "valid owner command schedule was rejected");
  }
  for (size_t i = 0; i < kSamples; ++i) {
    Require(std::isfinite(out[i]) && std::isfinite(aux[i]),
            "owner renderer produced non-finite mixed output");
  }
}

void Render(rings::Part* part, const LaneCommandSchedule& schedule,
            const float* input, float* out, float* aux) {
  rings::PerformanceState state = Performance();
  rings::Patch patch = Patch();
  RenderWithState(part, schedule, input, out, aux, state, patch);
}

rings::Patch TailPatch() {
  return rings::Patch{0.43f, 0.61f, 0.05f, 0.28f};
}

double LaneOutputEnergy(rings::Part* part, int voice) {
  float out[kSamples], aux[kSamples];
  part->HostCopyOwnerVoiceOutput(voice, out, aux, kSamples);
  double energy = 0.0;
  for (size_t i = 0; i < kSamples; ++i)
    energy += static_cast<double>(out[i]) * out[i] +
              static_cast<double>(aux[i]) * aux[i];
  return energy;
}

void TestCombinedOwnerStrumDispatch(
    rings::ResonatorModel model, const char* name) {
  Fixture combined;
  Fixture direct;
  combined.get()->set_model(model);
  direct.get()->set_model(model);
  float input[kSamples], combined_out[kSamples], combined_aux[kSamples];
  float direct_out[kSamples], direct_aux[kSamples];
  FillInput(input);

  // Two independent one-shot owners coincide with one coalesced T1|T3 edge.
  // Both owners are released at the same sample, while their resonators ring.
  const uint16_t offset = 11u;
  VoiceCommand commands[] = {
    Command(offset, 710u, ric::rings_event::kVoiceCommandNoteOn, 0u, 60u),
    Command(offset, 710u, ric::rings_event::kVoiceCommandNoteOff, 0u, 60u),
    Command(offset, 711u, ric::rings_event::kVoiceCommandNoteOn, 1u, 67u),
    Command(offset, 711u, ric::rings_event::kVoiceCommandNoteOff, 1u, 67u)
  };
  for (size_t i = 0; i < 4u; ++i)
    commands[i].source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
  LaneCommandSchedule schedule = Schedule(commands, 4u);
  const rings::StrumEvent strum = {offset, 3u};
  const rings::PerformanceState state = Performance();
  const rings::Patch patch = Patch();

  stmlib::Random::Seed(0x7a11c0deu);
  Require(combined.get()->ProcessWithVoiceCommandsAndStrumEvents(
              state, patch, input, combined_out, combined_aux, kSamples,
              schedule, &strum, 1u),
          "combined owner/Strummer dispatch rejected valid T1|T3 event");
  stmlib::Random::Seed(0x7a11c0deu);
  Require(direct.get()->ProcessWithVoiceCommands(
              state, patch, input, direct_out, direct_aux, kSamples, schedule),
          "reference owner-only dispatch rejected matching one-shot schedule");

  // The combined entry point must advance Part exactly once. Its output is
  // bit-identical to the same owner schedule rendered through the base API.
  for (size_t sample = 0; sample < kSamples; ++sample) {
    Require(combined_out[sample] == direct_out[sample] &&
                combined_aux[sample] == direct_aux[sample],
            "combined Strummer dispatch double-advanced or changed DSP output");
  }
  Require(!combined.get()->HostOwnerActive(0) &&
              !combined.get()->HostOwnerActive(1) &&
              combined.get()->HostOwnerId(0) == 0u &&
              combined.get()->HostOwnerId(1) == 0u,
          "same-sample one-shot NOTE_OFF did not release both owners");
  Require(LaneOutputEnergy(combined.get(), 0) > 1.0e-10 &&
              LaneOutputEnergy(combined.get(), 1) > 1.0e-10,
          "coalesced Strummer event failed to excite both allocated lanes");
  float lane_out[kSamples], lane_aux[kSamples];
  for (int voice = 0; voice < 2; ++voice) {
    combined.get()->HostCopyOwnerVoiceOutput(voice, lane_out, lane_aux, kSamples);
    for (size_t sample = 0; sample < offset; ++sample) {
      Require(lane_out[sample] == 0.0f && lane_aux[sample] == 0.0f,
              "one-shot strum produced lane audio before its exact sample");
    }
    Require(!combined.get()->VoiceTailDrained(voice),
            "newly excited one-shot lane was incorrectly marked drained");
  }

  // Invalid provenance is rejected before output, ownership or DSP changes.
  const double lane0_before =
      combined.get()->HostVoiceTailStateSumSquares(0);
  const double lane1_before =
      combined.get()->HostVoiceTailStateSumSquares(1);
  for (size_t sample = 0; sample < kSamples; ++sample)
    combined_out[sample] = 17.0f, combined_aux[sample] = -19.0f;
  rings::StrumEvent bad_offset = {static_cast<uint16_t>(kSamples), 1u};
  Require(!combined.get()->ProcessWithVoiceCommandsAndStrumEvents(
              state, patch, input, combined_out, combined_aux, kSamples,
              schedule, &bad_offset, 1u),
          "out-of-range Strummer event was accepted");
  for (size_t sample = 0; sample < kSamples; ++sample)
    Require(combined_out[sample] == 17.0f && combined_aux[sample] == -19.0f,
            "rejected Strummer event modified output buffers");
  Require(combined.get()->HostVoiceTailStateSumSquares(0) == lane0_before &&
              combined.get()->HostVoiceTailStateSumSquares(1) == lane1_before,
          "rejected Strummer event mutated resonator state");

  Require(!combined.get()->ProcessWithVoiceCommandsAndStrumEvents(
              state, patch, input, combined_out, combined_aux, kSamples,
              schedule, nullptr, 0u),
          "one-shot owner pair without a Strummer event was accepted");
  rings::StrumEvent unmatched = {12u, 1u};
  Require(!combined.get()->ProcessWithVoiceCommandsAndStrumEvents(
              state, patch, input, combined_out, combined_aux, kSamples,
              schedule, &unmatched, 1u),
          "Strummer event without a same-sample one-shot owner pair was accepted");
  rings::StrumEvent duplicate_offsets[] = {
    {offset, 1u}, {offset, 2u}
  };
  Require(!combined.get()->ProcessWithVoiceCommandsAndStrumEvents(
              state, patch, input, combined_out, combined_aux, kSamples,
              schedule, duplicate_offsets, 2u),
          "uncoalesced same-sample T1/T3 events were accepted");
  rings::StrumEvent invalid_mask = {offset, 4u};
  Require(!combined.get()->ProcessWithVoiceCommandsAndStrumEvents(
              state, patch, input, combined_out, combined_aux, kSamples,
              schedule, &invalid_mask, 1u),
          "invalid Strummer source mask was accepted");

  std::printf("PASS: %s combined owner/Strummer same-pass dispatch and atomic validation\\n",
              name);
}

void TestNaturalTailDrain(rings::ResonatorModel model, const char* name) {
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(model);
  float input[kSamples] = {};
  float out[kSamples], aux[kSamples];

  VoiceCommand notes[] = {
    Command(0u, 600u, ric::rings_event::kVoiceCommandNoteOn, 0u, 12u),
    Command(0u, 601u, ric::rings_event::kVoiceCommandNoteOn, 1u, 19u)
  };
  LaneCommandSchedule note_schedule = Schedule(notes, 2u);
  rings::PerformanceState state = Performance();
  rings::Patch patch = TailPatch();
  RenderWithState(part, note_schedule, input, out, aux, state, patch);
  Require(!part->VoiceTailDrained(0) && !part->VoiceTailDrained(1),
          "an actively owned voice was marked tail-drained");

  VoiceCommand release = Command(
      0u, 600u, ric::rings_event::kVoiceCommandNoteOff, 0u, 12u);
  LaneCommandSchedule release_schedule = Schedule(&release, 1u);
  RenderWithState(part, release_schedule, input, out, aux, state, patch);
  Require(part->VoiceTailEnergy(0) > 1.0e-10 &&
              !part->VoiceTailDrained(0),
          "NOTE_OFF did not leave a measurable lane-local tail");

  LaneCommandSchedule empty = Schedule(NULL, 0u);
  bool drained = false;
  for (size_t block = 0; block < 100000u; ++block) {
    RenderWithState(part, empty, input, out, aux, state, patch);
    if (part->VoiceTailDrained(0)) {
      drained = true;
      break;
    }
    Require(!part->VoiceTailDrained(1),
            "a still-owned lane was marked drained during silence");
  }
  if (!drained) {
    std::fprintf(stderr, "tail energy after drain window: %.12g\\n",
                 part->VoiceTailEnergy(0));
  }
  Require(drained,
          "released lane did not reach the measured tail-energy threshold");
  Require(part->VoiceTailEnergy(0) <= 1.0e-10,
          "tail-drained lane retained energy above the threshold");
  Require(!part->VoiceTailDrained(1),
          "owner-active lane was marked drained after the other lane decayed");
  std::printf("PASS: %s production per-lane tail energy drains independently\\n",
              name);
}

void TestOneShotStrumVoice(rings::ResonatorModel model, const char* name) {
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(model);
  float input[kSamples] = {};
  float out[kSamples], aux[kSamples];
  rings::PerformanceState state = Performance();
  rings::Patch patch = TailPatch();

  // A producer-expanded global T1/T3 gesture is one lane NOTE_ON followed by
  // NOTE_OFF at the same sample: excite one new voice, release its logical
  // owner immediately, and leave the resonator tail to decay naturally.
  const uint16_t trigger_sample = static_cast<uint16_t>(kSamples / 2u);
  VoiceCommand one_shot[] = {
    Command(trigger_sample, 640u, ric::rings_event::kVoiceCommandNoteOn,
            0u, 24u),
    Command(trigger_sample, 640u, ric::rings_event::kVoiceCommandNoteOff,
            0u, 24u)
  };
  LaneCommandSchedule schedule = Schedule(one_shot, 2u);
  RenderWithState(part, schedule, input, out, aux, state, patch);

  Require(!part->HostOwnerActive(0) && part->HostOwnerId(0) == 0u,
          "one-shot strum did not release its logical owner at the trigger sample");
  Require(part->VoiceTailEnergy(0) > 1.0e-10 &&
              !part->VoiceTailDrained(0),
          "one-shot strum failed to retain a natural resonator tail");
  float lane_out[kSamples], lane_aux[kSamples];
  part->HostCopyOwnerVoiceOutput(0, lane_out, lane_aux, kSamples);
  for (size_t sample = 0; sample < trigger_sample; ++sample) {
    Require(lane_out[sample] == 0.0f && lane_aux[sample] == 0.0f,
            "one-shot strum excited its lane before the trigger sample");
  }
  Require(LaneOutputEnergy(part, 0) > 1.0e-10,
          "one-shot strum did not produce lane-local audio");
  std::printf("PASS: %s one-shot strum excitation with immediate owner release\\n",
              name);
}

void TestModel(rings::ResonatorModel model, const char* name) {
  std::fprintf(stderr, "Testing owner renderer: %s\\n", name);
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(model);
  float input[kSamples], out[kSamples], aux[kSamples];
  FillInput(input);

  // Deliberately target lane 1 first, then lane 0 at a nonzero sample offset.
  // This order is not the legacy active_voice_ round-robin order.
  VoiceCommand initial[] = {
    Command(0u, 500u, ric::rings_event::kVoiceCommandNoteOn, 1u, 12u),
    Command(12u, 501u, ric::rings_event::kVoiceCommandNoteOn, 0u, 19u)
  };
  LaneCommandSchedule schedule = Schedule(initial, 2u);
  Render(part, schedule, input, out, aux);
  Require(part->HostOwnerActive(0) && part->HostOwnerActive(1),
          "both explicit lane owners should remain held");
  Require(part->HostOwnerId(0) == 501u && part->HostOwnerId(1) == 500u,
          "owner IDs were not retained on their explicit lanes");
  Require(part->HostOwnerNote(0) == 19.0f &&
              part->HostOwnerNote(1) == 12.0f,
          "NOTE_ON changed the wrong lane's pitch");
  float lane0_out[kSamples], lane0_aux[kSamples];
  part->HostCopyOwnerVoiceOutput(0, lane0_out, lane0_aux, kSamples);
  for (size_t sample = 0; sample < 12u; ++sample) {
    Require(lane0_out[sample] == 0.0f && lane0_aux[sample] == 0.0f,
            "lane 0 was excited before its sample-positioned NOTE_ON");
  }
  Require(LaneOutputEnergy(part, 0) > 1.0e-10 &&
              LaneOutputEnergy(part, 1) > 1.0e-10,
          "both independently addressed lanes must render nonzero output");
  Require(part->HostVoiceTailStateSumSquares(0) > 0.0 &&
              part->HostVoiceTailStateSumSquares(1) > 0.0,
          "both lanes must retain independent DSP state");

  // Release lane 0 only. Its resonator tail must continue while lane 1 stays held.
  VoiceCommand release = Command(
      6u, 501u, ric::rings_event::kVoiceCommandNoteOff, 0u, 19u);
  LaneCommandSchedule release_schedule = Schedule(&release, 1u);
  Render(part, release_schedule, input, out, aux);
  Require(!part->HostOwnerActive(0) && part->HostOwnerActive(1),
          "NOTE_OFF did not release only its named owner");
  Require(part->HostOwnerId(1) == 500u && part->HostOwnerNote(1) == 12.0f,
          "NOTE_OFF changed the other lane's owner or pitch");
  Require(part->HostVoiceTailStateSumSquares(0) > 0.0,
          "NOTE_OFF cleared the released lane's natural tail");
  Require(part->VoiceTailEnergy(0) > 1.0e-10 &&
              !part->VoiceTailDrained(0),
          "released lane was marked drained while its tail still had energy");
  Require(part->HostVoiceTailStateSumSquares(1) > 0.0 &&
              !part->VoiceTailDrained(1),
          "NOTE_OFF damaged or marked the still-held lane drained");

  // Retrigger lane 1 without clearing the released lane's tail.
  VoiceCommand retrigger = Command(
      12u, 500u, ric::rings_event::kVoiceCommandRetrigger, 1u, 12u);
  LaneCommandSchedule retrigger_schedule = Schedule(&retrigger, 1u);
  Render(part, retrigger_schedule, input, out, aux);
  Require(part->HostOwnerActive(1) && part->HostOwnerId(1) == 500u,
          "RETRIGGER changed lane 1 ownership");
  Require(!part->HostOwnerActive(0) &&
              part->HostVoiceTailStateSumSquares(0) > 0.0,
          "RETRIGGER on lane 1 cleared lane 0's released tail");

  // An explicit steal resets lane 0 before the new excitation. Lane 1 remains
  // owned and must continue rendering with its original pitch/state.
  const uint8_t lane0_resets_before = part->HostOwnerResetCount(0);
  const uint8_t lane1_resets_before = part->HostOwnerResetCount(1);
  VoiceCommand steal = Command(
      10u, 502u, ric::rings_event::kVoiceCommandNoteOn, 0u, 24u, true);
  LaneCommandSchedule steal_schedule = Schedule(&steal, 1u);
  Render(part, steal_schedule, input, out, aux);
  Require(part->HostOwnerResetCount(0) == lane0_resets_before + 1u &&
              part->HostOwnerResetCount(1) == lane1_resets_before,
          "explicit steal reset a lane other than its named destination");
  Require(part->HostOwnerActive(0) && part->HostOwnerId(0) == 502u &&
              part->HostOwnerNote(0) == 24.0f,
          "explicit steal did not assign the new owner to lane 0");
  Require(part->HostOwnerActive(1) && part->HostOwnerId(1) == 500u &&
              part->HostOwnerNote(1) == 12.0f,
          "resetting lane 0 changed lane 1 ownership or pitch");
  Require(part->HostVoiceTailStateSumSquares(1) > 0.0 &&
              !part->VoiceTailDrained(1),
          "resetting lane 0 cleared or drained lane 1's DSP state");
  Require(LaneOutputEnergy(part, 1) > 1.0e-10,
          "lane 1 stopped rendering after lane 0 was stolen");

  // A malformed schedule is rejected before output, owner or DSP state changes.
  const double lane0_before = part->HostVoiceTailStateSumSquares(0);
  const double lane1_before = part->HostVoiceTailStateSumSquares(1);
  const uint16_t owner0_before = part->HostOwnerId(0);
  const uint16_t owner1_before = part->HostOwnerId(1);
  LaneCommandSchedule malformed = steal_schedule;
  malformed.ordered[0].sample_offset = static_cast<uint16_t>(kSamples);
  for (size_t i = 0; i < kSamples; ++i) out[i] = 17.0f, aux[i] = -19.0f;
  rings::PerformanceState state = Performance();
  rings::Patch patch = Patch();
  Require(!part->ProcessWithVoiceCommands(
              state, patch, input, out, aux, kSamples, malformed),
          "malformed owner schedule was accepted");
  for (size_t i = 0; i < kSamples; ++i)
    Require(out[i] == 17.0f && aux[i] == -19.0f,
            "rejected owner schedule modified output buffers");
  Require(part->HostOwnerId(0) == owner0_before &&
              part->HostOwnerId(1) == owner1_before &&
              part->HostVoiceTailStateSumSquares(0) == lane0_before &&
              part->HostVoiceTailStateSumSquares(1) == lane1_before,
          "rejected owner schedule mutated owner or DSP state");

  std::printf("PASS: %s owner-addressed lanes, release tails, retrigger, steal and atomic rejection\n",
              name);
}
void TestPitchOnly(rings::ResonatorModel model, const char* name) {
  using namespace ric::rings_event;
  Fixture fixture;
  rings::Part* part = fixture.get();
  part->set_model(model);
  float input[kSamples] = {}, out[kSamples], aux[kSamples];
  rings::PerformanceState state = Performance();
  state.internal_exciter = false;
  rings::Patch patch = Patch();
  VoiceCommand on = Command(0u, 700u, kVoiceCommandNoteOn, 0u, 12u);
  on.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
  RenderWithState(part, Schedule(&on, 1u), input, out, aux, state, patch);
  const uint32_t resets = part->HostOwnerResetCount(0);
  VoiceCommand pitch = Command(7u, 700u, kVoiceCommandPitch, 0u, 19u);
  pitch.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
  pitch.velocity = 0u;
  state.internal_exciter = true;
  RenderWithState(part, Schedule(&pitch, 1u), input, out, aux, state, patch);
  Require(part->HostOwnerActive(0) && part->HostOwnerId(0) == 700u &&
              part->HostOwnerNote(0) == 19.0f &&
              part->HostOwnerResetCount(0) == resets,
          "pitch-only changed owner, reset or failed to update note");
  Require(!part->HostOwnerActive(1), "pitch-only allocated a second lane");
  VoiceCommand retrigger = on;
  retrigger.kind = kVoiceCommandRetrigger;
  retrigger.sample_offset = pitch.sample_offset;
  retrigger.note = pitch.note;
  VoiceCommand reversed[] = {retrigger, pitch};
  auto malformed = Schedule(reversed, 2u);
  for (size_t i = 0; i < kSamples; ++i) out[i] = 17.0f, aux[i] = -19.0f;
  Require(!part->ProcessWithVoiceCommands(state, patch, input, out, aux,
              kSamples, malformed), "pitch after coincident trigger accepted");
  for (size_t i = 0; i < kSamples; ++i)
    Require(out[i] == 17.0f && aux[i] == -19.0f,
            "rejected pitch sequence changed output");
  VoiceCommand ordered[] = {pitch, retrigger};
  RenderWithState(part, Schedule(ordered, 2u), input, out, aux, state, patch);
  VoiceCommand stale = pitch;
  stale.owner_id++;
  malformed = Schedule(&stale, 1u);
  Require(!part->ProcessWithVoiceCommands(state, patch, input, out, aux,
              kSamples, malformed), "stale pitch owner accepted");
  VoiceCommand off = on;
  off.kind = kVoiceCommandNoteOff;
  off.velocity = 0u;
  off.note = pitch.note;
  RenderWithState(part, Schedule(&off, 1u), input, out, aux, state, patch);
  malformed = Schedule(&pitch, 1u);
  Require(!part->ProcessWithVoiceCommands(state, patch, input, out, aux,
              kSamples, malformed), "pitch changed released tail");
  std::printf("PASS: %s native pitch-only owner and ordering\n", name);
}

}  // namespace

int main() {
  TestPitchOnly(rings::RESONATOR_MODEL_MODAL, "Modal");
  TestPitchOnly(rings::RESONATOR_MODEL_FM_VOICE, "FM Voice");
  TestPitchOnly(rings::RESONATOR_MODEL_STRING, "Inharmonic String");
  TestPitchOnly(rings::RESONATOR_MODEL_SYMPATHETIC_STRING, "Sympathetic String");
  TestPitchOnly(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED, "Quantized Sympathetic Strings");
  TestModel(rings::RESONATOR_MODEL_MODAL, "Modal");
  TestModel(rings::RESONATOR_MODEL_FM_VOICE, "FM Voice");
  TestModel(rings::RESONATOR_MODEL_STRING, "Inharmonic String");
  TestModel(rings::RESONATOR_MODEL_SYMPATHETIC_STRING, "Sympathetic String");
  TestModel(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
            "Quantized Sympathetic Strings");
  TestOneShotStrumVoice(rings::RESONATOR_MODEL_MODAL, "Modal");
  TestOneShotStrumVoice(rings::RESONATOR_MODEL_FM_VOICE, "FM Voice");
  TestOneShotStrumVoice(rings::RESONATOR_MODEL_STRING, "Inharmonic String");
  TestOneShotStrumVoice(rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
                       "Sympathetic String");
  TestOneShotStrumVoice(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
                       "Quantized Sympathetic Strings");
  TestCombinedOwnerStrumDispatch(rings::RESONATOR_MODEL_MODAL, "Modal");
  TestCombinedOwnerStrumDispatch(rings::RESONATOR_MODEL_FM_VOICE, "FM Voice");
  TestCombinedOwnerStrumDispatch(rings::RESONATOR_MODEL_STRING, "Inharmonic String");
  TestCombinedOwnerStrumDispatch(rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
                                 "Sympathetic String");
  TestCombinedOwnerStrumDispatch(
      rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
      "Quantized Sympathetic Strings");
  TestNaturalTailDrain(rings::RESONATOR_MODEL_MODAL, "Modal");
  TestNaturalTailDrain(rings::RESONATOR_MODEL_FM_VOICE, "FM Voice");
  TestNaturalTailDrain(rings::RESONATOR_MODEL_STRING, "Inharmonic String");
  TestNaturalTailDrain(rings::RESONATOR_MODEL_SYMPATHETIC_STRING,
                       "Sympathetic String");
  TestNaturalTailDrain(rings::RESONATOR_MODEL_SYMPATHETIC_STRING_QUANTIZED,
                       "Quantized Sympathetic Strings");
  return 0;
}
