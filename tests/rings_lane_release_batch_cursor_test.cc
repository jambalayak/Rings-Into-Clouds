#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "rings_lane_command_cursor.h"

using namespace ric::rings_event;

static void Require(bool ok, const char* message) {
  if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}

static VoiceCommand Release(uint16_t offset, uint8_t voice, uint16_t owner,
                            uint8_t source, uint8_t batch_kind,
                            uint8_t batch_index, uint8_t batch_count) {
  VoiceCommand command = {};
  command.sample_offset = offset;
  command.owner_id = owner;
  command.kind = kVoiceCommandNoteOff;
  command.source = source;
  command.voice = voice;
  command.note = static_cast<uint8_t>(60u + voice);
  command.batch_kind = batch_kind;
  command.batch_index = batch_index;
  command.batch_count = batch_count;
  return command;
}

static void TestReleaseAllBatchKeepsDifferentOwnersAtomic() {
  VoiceCommand input[] = {
    Release(0u, 0u, 101u, 1u, kVoiceBatchReleaseAll, 0u, 2u),
    Release(0u, 1u, 202u, 2u, kVoiceBatchReleaseAll, 1u, 2u)
  };
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(4u, input, 2u, &schedule),
          "valid release-all batch rejected");
  LaneCommandCursor cursor = {};
  Require(InitLaneCommandCursor(&schedule, 24u, &cursor),
          "release-all cursor init failed");
  VoiceCommand output[2] = {};
  uint8_t count = 77u;
  Require(ConsumeLaneCommandBatchAtSample(&cursor, 0u, output, 1u, &count) ==
              kLaneCursorInvalid && cursor.next_index == 0u && count == 77u,
          "undersized release-all capacity partially consumed action");
  Require(ConsumeLaneCommandBatchAtSample(&cursor, 0u, output, 2u, &count) ==
              kLaneCursorCommandConsumed && count == 2u &&
              cursor.next_index == 2u,
          "complete release-all batch was not consumed atomically");
  Require(output[0].owner_id == 101u && output[1].owner_id == 202u &&
          output[0].source == 1u && output[1].source == 2u &&
          output[0].batch_kind == kVoiceBatchReleaseAll &&
          output[1].batch_kind == kVoiceBatchReleaseAll,
          "release-all lost per-owner identity or batch kind");
  Require(LaneCommandCursorComplete(&cursor),
          "release-all cursor did not complete");
}

static void TestMidiBulkReleaseBatchKeepsChannelOwnersAtomic() {
  VoiceCommand input[] = {
    Release(11u, 0u, 1u, 2u, kVoiceBatchMidiRelease, 0u, 2u),
    Release(11u, 3u, 130u, 2u, kVoiceBatchMidiRelease, 1u, 2u)
  };
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(4u, input, 2u, &schedule),
          "valid MIDI bulk-release batch rejected");
  LaneCommandCursor cursor = {};
  Require(InitLaneCommandCursor(&schedule, 24u, &cursor),
          "MIDI release cursor init failed");
  VoiceCommand output[2] = {};
  uint8_t count = 0u;
  Require(ConsumeLaneCommandBatchAtSample(&cursor, 10u, output, 2u, &count) ==
              kLaneCursorNoCommandAtSample && cursor.next_index == 0u,
          "MIDI release batch consumed before its exact sample");
  Require(ConsumeLaneCommandBatchAtSample(&cursor, 11u, output, 2u, &count) ==
              kLaneCursorCommandConsumed && count == 2u,
          "MIDI bulk-release batch was not consumed at its exact sample");
  Require(output[0].owner_id == 1u && output[1].owner_id == 130u &&
          output[0].voice == 0u && output[1].voice == 3u &&
          output[0].batch_index == 0u && output[1].batch_index == 1u &&
          output[0].batch_count == 2u && output[1].batch_count == 2u,
          "MIDI release batch lost owner/lane identity or cardinality");
  Require(LaneCommandCursorComplete(&cursor),
          "MIDI release cursor did not complete");
}

int main() {
  TestReleaseAllBatchKeepsDifferentOwnersAtomic();
  TestMidiBulkReleaseBatchKeepsChannelOwnersAtomic();
  std::puts("Rings release batch cursor tests: PASS");
  return 0;
}
