// SPDX-License-Identifier: GPL-3.0-only
// DSP-facing stable per-lane timeline and failure-atomicity tests.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "rings_modal_lane_timeline.h"

namespace {
using namespace ric::rings_event;
void Require(bool ok, const char* why) {
  if (!ok) {
    std::fprintf(stderr, "FAIL: %s\n", why);
    std::exit(1);
  }
}
void RunTimeline() {
  VoiceCommand commands[5] = {};
  commands[0] = VoiceCommand{0, 11, kVoiceCommandNoteOn, 1, 0, 60, 100, 0, 0, 1, kVoiceBatchNoteGroup, 0};
  commands[1] = VoiceCommand{3, 22, kVoiceCommandNoteOn, 2, 1, 67, 90, 0, 0, 1, kVoiceBatchNoteGroup, 0};
  commands[2] = VoiceCommand{9, 11, kVoiceCommandRetrigger, 1, 0, 62, 100, 0, 0, 1, kVoiceBatchNoteGroup, 0};
  commands[3] = VoiceCommand{13, 22, kVoiceCommandNoteOff, 2, 1, 67, 0, 0, 0, 1, kVoiceBatchNoteGroup, 0};
  commands[4] = VoiceCommand{17, 0, kVoiceCommandStrum, 0, kGlobalCommandVoice, 0, 0, 3, 0, 1, kVoiceBatchStrum, 0};
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(2, commands, 5, &schedule),
          "valid owner-addressed command stream was rejected");

  ModalLaneTimeline timeline = {};
  Require(BuildModalLaneTimeline(schedule, 32, &timeline),
          "valid Modal lane timeline was rejected");
  Require(timeline.polyphony == 2 && timeline.lane_counts[0] == 2 &&
          timeline.lane_counts[1] == 2 && timeline.global_count == 1,
          "commands were not partitioned by allocated lane");
  Require(timeline.lanes[0][0].kind == kVoiceCommandNoteOn &&
          timeline.lanes[0][0].owner_id == 11 &&
          timeline.lanes[0][0].note == 60 &&
          timeline.lanes[0][1].kind == kVoiceCommandRetrigger &&
          timeline.lanes[0][1].sample_offset == 9 &&
          timeline.lanes[0][1].note == 62,
          "lane zero lost owner, pitch, or stable event order");
  Require(timeline.lanes[1][0].kind == kVoiceCommandNoteOn &&
          timeline.lanes[1][0].owner_id == 22 &&
          timeline.lanes[1][1].kind == kVoiceCommandNoteOff &&
          timeline.lanes[1][1].note == 67 &&
          timeline.lanes[1][1].sample_offset == 13,
          "NOTE_OFF did not remain attached to its original lane and pitch");
  Require(timeline.global[0].kind == kVoiceCommandStrum &&
          timeline.global[0].trigger_mask == 3,
          "global coincident T1/T3 strum was not preserved");
  Require(timeline.ordered_count == 5 &&
          timeline.ordered[0].kind == kVoiceCommandNoteOn &&
          timeline.ordered[1].kind == kVoiceCommandNoteOn &&
          timeline.ordered[2].kind == kVoiceCommandRetrigger &&
          timeline.ordered[3].kind == kVoiceCommandNoteOff &&
          timeline.ordered[4].kind == kVoiceCommandStrum &&
          timeline.ordered[4].sample_offset == 17,
          "DSP timeline lost merged cross-lane/global event order");
}

void RunAtomicRejection() {
  VoiceCommand commands[2] = {};
  commands[0] = VoiceCommand{0, 1, kVoiceCommandNoteOn, 1, 0, 60, 100, 0, 0, 1, kVoiceBatchNoteGroup, 0};
  commands[1] = VoiceCommand{4, 1, kVoiceCommandNoteOff, 1, 1, 60, 0, 0, 0, 1, kVoiceBatchNoteGroup, 0};
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(2, commands, 2, &schedule),
          "test setup command schedule rejected");
  // Corrupt the already-built schedule as a defensive-boundary test.
  schedule.ordered[1].voice = 7;
  ModalLaneTimeline timeline;
  std::memset(&timeline, 0x5a, sizeof(timeline));
  ModalLaneTimeline before;
  std::memcpy(&before, &timeline, sizeof(before));
  Require(!BuildModalLaneTimeline(schedule, 32, &timeline),
          "out-of-range lane was accepted");
  Require(std::memcmp(&timeline, &before, sizeof(timeline)) == 0,
          "failed timeline build partially mutated its destination");

  schedule.ordered[1].voice = 1;
  schedule.ordered[1].sample_offset = 32;
  Require(!BuildModalLaneTimeline(schedule, 32, &timeline),
          "out-of-block command was accepted");
  Require(std::memcmp(&timeline, &before, sizeof(timeline)) == 0,
          "out-of-block failure changed the destination");

  // The merged stream and its lane/global indexes are two views of the same
  // commands. Corrupting either view must be rejected before publishing a
  // partially trusted DSP timeline.
  VoiceCommand valid[2] = {};
  valid[0] = VoiceCommand{2, 9, kVoiceCommandNoteOn, 1, 0, 64, 100, 0, 0, 1, kVoiceBatchNoteGroup, 0};
  valid[1] = VoiceCommand{7, 0, kVoiceCommandStrum, 0,
                          kGlobalCommandVoice, 0, 0, 1, 0, 1, kVoiceBatchStrum, 0};
  LaneCommandSchedule partitioned = {};
  Require(BuildLaneCommandSchedule(1, valid, 2, &partitioned),
          "partition-integrity setup rejected");
  partitioned.lanes[0][0].note = 65;
  Require(!BuildModalLaneTimeline(partitioned, 32, &timeline),
          "divergent lane partition was accepted");
  Require(std::memcmp(&timeline, &before, sizeof(timeline)) == 0,
          "lane-partition rejection changed the destination");

  Require(BuildLaneCommandSchedule(1, valid, 2, &partitioned),
          "global-partition setup rejected");
  partitioned.global[0].trigger_mask = 2;
  Require(!BuildModalLaneTimeline(partitioned, 32, &timeline),
          "divergent global partition was accepted");
  Require(std::memcmp(&timeline, &before, sizeof(timeline)) == 0,
          "global-partition rejection changed the destination");

  VoiceCommand stolen = {};
  stolen.sample_offset = 5u;
  stolen.owner_id = 44u;
  stolen.kind = kVoiceCommandNoteOn;
  stolen.source = 1u;
  stolen.voice = 0u;
  stolen.note = 72u;
  stolen.velocity = 100u;
  stolen.batch_index = 0u;
  stolen.batch_count = 1u;
  stolen.batch_kind = kVoiceBatchNoteGroup;
  stolen.reset_before_note_on = 1u;
  Require(BuildLaneCommandSchedule(1, &stolen, 1, &partitioned),
          "stolen NOTE_ON reset marker setup rejected");
  partitioned.lanes[0][0].reset_before_note_on = 0u;
  Require(!BuildModalLaneTimeline(partitioned, 32, &timeline),
          "divergent stolen-lane reset marker was accepted");
  Require(std::memcmp(&timeline, &before, sizeof(timeline)) == 0,
          "reset-marker partition rejection changed the destination");
}
}  // namespace

int main() {
  RunTimeline();
  RunAtomicRejection();
  std::puts("Rings Modal lane timeline tests: PASS");
  return 0;
}
