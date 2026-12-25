#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "rings_clouds_abi.h"
#include "rings_lane_command_dispatch.h"

using namespace ric::rings_event;

static void Require(bool ok, const char* message) {
  if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
static VoiceCommand Note(uint16_t offset, uint8_t kind, uint8_t voice,
                         uint16_t owner, uint8_t note) {
  VoiceCommand c = {};
  c.sample_offset = offset; c.kind = kind; c.voice = voice;
  c.owner_id = owner; c.note = note; c.velocity = 100u;
  c.batch_index = 0u; c.batch_count = 1u;
  c.batch_kind = kVoiceBatchNoteGroup;
  return c;
}
static void TestRoutesCommandsToPersistentLanes() {
  VoiceCommand commands[5] = {};
  commands[0] = Note(2u, kVoiceCommandNoteOn, 0u, 11u, 60u);
  commands[1] = Note(2u, kVoiceCommandNoteOn, 2u, 11u, 64u);
  commands[0].batch_count = commands[1].batch_count = 2u;
  commands[0].batch_index = 0u; commands[1].batch_index = 1u;
  commands[2].sample_offset = 5u;
  commands[2].kind = kVoiceCommandStrum;
  commands[2].voice = kGlobalCommandVoice;
  commands[2].trigger_mask = 3u;
  commands[2].batch_count = 1u; commands[2].batch_kind = kVoiceBatchStrum;
  commands[3] = Note(9u, kVoiceCommandRetrigger, 2u, 11u, 64u);
  commands[4] = Note(20u, kVoiceCommandNoteOff, 0u, 11u, 60u);
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(4u, commands, 5u, &schedule),
          "valid command schedule rejected");
  Require(schedule.polyphony == 4u && schedule.lane_counts[0] == 2u &&
          schedule.lane_counts[2] == 2u && schedule.global_count == 1u &&
          schedule.ordered_count == 5u,
          "commands routed to wrong persistent lanes");
  Require(schedule.lanes[0][0].sample_offset == 2u &&
          schedule.lanes[0][1].sample_offset == 20u &&
          schedule.lanes[2][0].sample_offset == 2u &&
          schedule.lanes[2][1].kind == kVoiceCommandRetrigger,
          "per-lane event order or sample offsets changed");
  Require(schedule.global[0].sample_offset == 5u &&
          schedule.global[0].trigger_mask == 3u,
          "global strum lost sample position or source mask");
  Require(schedule.ordered[0].voice == 0u &&
          schedule.ordered[1].voice == 2u &&
          schedule.ordered[2].kind == kVoiceCommandStrum &&
          schedule.ordered[3].kind == kVoiceCommandRetrigger &&
          schedule.ordered[4].kind == kVoiceCommandNoteOff,
          "merged schedule lost cross-lane/global transaction order");
}
static void TestEqualOffsetOrderIsStable() {
  VoiceCommand commands[3] = {
    Note(7u, kVoiceCommandNoteOff, 1u, 22u, 60u),
    Note(7u, kVoiceCommandNoteOn, 1u, 23u, 67u),
    Note(7u, kVoiceCommandRetrigger, 1u, 24u, 72u)
  };
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(3u, commands, 3u, &schedule),
          "equal-offset command group rejected");
  Require(schedule.lane_counts[1] == 3u &&
          schedule.lanes[1][0].kind == kVoiceCommandNoteOff &&
          schedule.lanes[1][1].kind == kVoiceCommandNoteOn &&
          schedule.lanes[1][2].kind == kVoiceCommandRetrigger,
          "same-sample transaction ordering was not preserved");
}
static void TestResetMarkerIsPreservedAndRestrictedToStolenNoteOn() {
  VoiceCommand stolen = Note(3u, kVoiceCommandNoteOn, 1u, 55u, 67u);
  stolen.reset_before_note_on = 1u;
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(4u, &stolen, 1u, &schedule),
          "valid stolen NOTE_ON reset marker rejected");
  Require(schedule.ordered[0].reset_before_note_on == 1u &&
          schedule.lanes[1][0].reset_before_note_on == 1u,
          "lane dispatcher dropped explicit reset marker");

  VoiceCommand invalid = Note(4u, kVoiceCommandNoteOff, 1u, 55u, 67u);
  invalid.reset_before_note_on = 1u;
  std::memset(&schedule, 0x4d, sizeof(schedule));
  LaneCommandSchedule before = schedule;
  Require(!BuildLaneCommandSchedule(4u, &invalid, 1u, &schedule),
          "reset marker on NOTE_OFF was accepted");
  Require(std::memcmp(&schedule, &before, sizeof(schedule)) == 0,
          "invalid reset marker partially modified lane schedule");

  invalid = Note(4u, kVoiceCommandNoteOn, 1u, 55u, 67u);
  invalid.reset_before_note_on = 2u;
  Require(!BuildLaneCommandSchedule(4u, &invalid, 1u, &schedule),
          "non-boolean reset marker was accepted");
  Require(std::memcmp(&schedule, &before, sizeof(schedule)) == 0,
          "non-boolean reset marker partially modified lane schedule");

  invalid = Note(4u, kVoiceCommandRetrigger, 1u, 55u, 67u);
  invalid.reset_before_note_on = 1u;
  Require(!BuildLaneCommandSchedule(4u, &invalid, 1u, &schedule),
          "reset marker on RETRIGGER was accepted");
  Require(std::memcmp(&schedule, &before, sizeof(schedule)) == 0,
          "invalid RETRIGGER marker partially modified lane schedule");

  invalid = {};
  invalid.sample_offset = 4u;
  invalid.kind = kVoiceCommandStrum;
  invalid.voice = kGlobalCommandVoice;
  invalid.trigger_mask = 1u;
  invalid.batch_count = 1u;
  invalid.batch_kind = kVoiceBatchStrum;
  invalid.reset_before_note_on = 1u;
  Require(!BuildLaneCommandSchedule(4u, &invalid, 1u, &schedule),
          "reset marker on global STRUM was accepted");
  Require(std::memcmp(&schedule, &before, sizeof(schedule)) == 0,
          "invalid STRUM marker partially modified lane schedule");
}
static ric_rings_voice_command_t AbiCommand(const VoiceCommand& source) {
  ric_rings_voice_command_t command = {};
  command.sample_offset = source.sample_offset;
  command.owner_id = source.owner_id;
  command.kind = source.kind;
  command.source = source.source;
  command.voice = source.voice;
  command.note = source.note;
  command.velocity = source.velocity;
  command.trigger_mask = source.trigger_mask;
  command.batch_index = source.batch_index;
  command.batch_count = source.batch_count;
  command.batch_kind = source.batch_kind;
  command.reset_before_note_on = source.reset_before_note_on;
  return command;
}
static void TestAbiCommandsScheduleWithoutNativeArray() {
  VoiceCommand native[5] = {};
  native[0] = Note(2u, kVoiceCommandNoteOn, 0u, 11u, 60u);
  native[1] = Note(2u, kVoiceCommandNoteOn, 2u, 11u, 64u);
  native[0].batch_count = native[1].batch_count = 2u;
  native[0].batch_index = 0u; native[1].batch_index = 1u;
  native[2].sample_offset = 5u;
  native[2].kind = kVoiceCommandStrum;
  native[2].voice = kGlobalCommandVoice;
  native[2].trigger_mask = 3u;
  native[2].batch_count = 1u; native[2].batch_kind = kVoiceBatchStrum;
  native[3] = Note(9u, kVoiceCommandRetrigger, 2u, 11u, 64u);
  native[4] = Note(20u, kVoiceCommandNoteOff, 0u, 11u, 60u);
  ric_rings_voice_command_t abi[5] = {};
  for (size_t i = 0; i < 5u; ++i) abi[i] = AbiCommand(native[i]);
  LaneCommandSchedule native_schedule = {}, abi_schedule = {};
  Require(BuildLaneCommandSchedule(4u, native, 5u, &native_schedule),
          "native command schedule rejected");
  Require(BuildLaneCommandSchedule(4u, abi, 5u, &abi_schedule),
          "C ABI command schedule rejected");
  Require(std::memcmp(&native_schedule, &abi_schedule,
                      sizeof(native_schedule)) == 0,
          "C ABI scheduling changed lane routing or command ordering");

  abi[4].kind = 99u;
  std::memset(&abi_schedule, 0x37, sizeof(abi_schedule));
  LaneCommandSchedule before = abi_schedule;
  Require(!BuildLaneCommandSchedule(4u, abi, 5u, &abi_schedule),
          "invalid ABI command kind unexpectedly accepted");
  Require(std::memcmp(&abi_schedule, &before, sizeof(abi_schedule)) == 0,
          "invalid ABI schedule partially modified destination");
}
static void TestInvalidScheduleIsAtomic() {
  VoiceCommand commands[2] = {
    Note(4u, kVoiceCommandNoteOn, 0u, 31u, 60u),
    Note(3u, kVoiceCommandNoteOff, 0u, 31u, 60u)
  };
  LaneCommandSchedule schedule = {};
  std::memset(&schedule, 0x5a, sizeof(schedule));
  LaneCommandSchedule before = schedule;
  Require(!BuildLaneCommandSchedule(4u, commands, 2u, &schedule),
          "descending sample offsets accepted");
  Require(std::memcmp(&schedule, &before, sizeof(schedule)) == 0,
          "invalid schedule partially modified output");
  commands[1] = Note(5u, kVoiceCommandNoteOn, 4u, 32u, 64u);
  Require(!BuildLaneCommandSchedule(4u, commands, 2u, &schedule),
          "out-of-range lane accepted");
  Require(std::memcmp(&schedule, &before, sizeof(schedule)) == 0,
          "invalid lane partially modified output");
  commands[0] = Note(7u, kVoiceCommandNoteOn, 0u, 40u, 60u);
  commands[1] = Note(7u, kVoiceCommandNoteOn, 1u, 40u, 64u);
  commands[0].batch_count = 2u; commands[1].batch_count = 2u;
  commands[0].batch_index = 0u; commands[1].batch_index = 0u;
  Require(!BuildLaneCommandSchedule(4u, commands, 2u, &schedule),
          "incomplete same-sample chord batch accepted");
  Require(std::memcmp(&schedule, &before, sizeof(schedule)) == 0,
          "incomplete batch partially modified schedule");
}
static void TestMixedSequencerSlideBatch() {
  VoiceCommand native[3] = {
    Note(10u,kVoiceCommandPitch,0u,42u,67u),
    Note(10u,kVoiceCommandNoteOn,2u,42u,71u),
    Note(10u,kVoiceCommandNoteOff,1u,42u,64u)
  };
  native[0].velocity=0u; native[2].velocity=0u;
  ric_rings_voice_command_t abi[3] = {};
  for(unsigned i=0;i<3;++i) {
    native[i].source=RIC_RINGS_NOTE_SOURCE_SEQUENCER;
    native[i].batch_count=3u; native[i].batch_index=i;
    abi[i]=AbiCommand(native[i]);
  }
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(4u,abi,3u,&schedule),
          "mixed sequencer slide rejected at DSP lane dispatch");
  Require(schedule.ordered_count==3u &&
          schedule.lanes[0][0].kind==kVoiceCommandPitch &&
          schedule.lanes[2][0].kind==kVoiceCommandNoteOn &&
          schedule.lanes[1][0].kind==kVoiceCommandNoteOff,
          "mixed slide commands routed incorrectly");
  LaneCommandSchedule before=schedule;
  abi[2].owner_id=43u;
  Require(!BuildLaneCommandSchedule(4u,abi,3u,&schedule),
          "mixed owner slide accepted");
  Require(std::memcmp(&before,&schedule,sizeof(schedule))==0,
          "invalid slide modified schedule");
}
int main() {
  TestMixedSequencerSlideBatch();
  TestRoutesCommandsToPersistentLanes();
  TestEqualOffsetOrderIsStable();
  TestResetMarkerIsPreservedAndRestrictedToStolenNoteOn();
  TestInvalidScheduleIsAtomic();
  TestAbiCommandsScheduleWithoutNativeArray();
  std::puts("Rings lane command dispatch tests: PASS");
  return 0;
}
