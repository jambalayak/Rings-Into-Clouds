#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "rings_lane_command_cursor.h"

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
  return c;
}
static VoiceCommand Strum(uint16_t offset, uint8_t mask) {
  VoiceCommand c = {};
  c.sample_offset = offset; c.kind = kVoiceCommandStrum;
  c.voice = kGlobalCommandVoice; c.trigger_mask = mask;
  c.batch_index = 0u; c.batch_count = 1u;
  return c;
}
static void TestConsumesMergedEventsExactlyOnce() {
  VoiceCommand input[] = {
    Note(0u, kVoiceCommandNoteOn, 0u, 10u, 60u),
    Strum(3u, 1u),
    Note(3u, kVoiceCommandNoteOn, 2u, 10u, 64u),
    Note(3u, kVoiceCommandRetrigger, 0u, 10u, 60u),
    Strum(7u, 2u),
    Note(23u, kVoiceCommandNoteOff, 0u, 10u, 60u)
  };
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(4u, input, 6u, &schedule),
          "valid merged schedule rejected");
  LaneCommandCursor cursor = {};
  Require(InitLaneCommandCursor(&schedule, 24u, &cursor),
          "valid block cursor rejected");
  uint8_t seen = 0u;
  VoiceCommand command = {};
  for (uint16_t sample = 0u; sample < 24u; ++sample) {
    for (;;) {
      const LaneCommandCursorResult result =
          ConsumeLaneCommandAtSample(&cursor, sample, &command);
      if (result == kLaneCursorNoCommandAtSample) break;
      Require(result == kLaneCursorCommandConsumed,
              "cursor reported invalid while walking every sample");
      Require(command.sample_offset == sample,
              "cursor returned command at the wrong sample");
      Require(command.kind == input[seen].kind &&
              command.voice == input[seen].voice &&
              command.trigger_mask == input[seen].trigger_mask,
              "cursor changed stable merged event order");
      ++seen;
    }
  }
  Require(seen == 6u && LaneCommandCursorComplete(&cursor),
          "cursor did not consume every command exactly once");
}
static void TestSkippedEventIsReported() {
  VoiceCommand input = Note(4u, kVoiceCommandNoteOn, 1u, 20u, 67u);
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(2u, &input, 1u, &schedule),
          "single command schedule rejected");
  LaneCommandCursor cursor = {};
  Require(InitLaneCommandCursor(&schedule, 24u, &cursor),
          "single command cursor rejected");
  VoiceCommand output = {};
  Require(ConsumeLaneCommandAtSample(&cursor, 5u, &output) ==
              kLaneCursorInvalid,
          "skipped event was silently discarded");
  Require(cursor.next_index == 0u,
          "skipped-event error advanced the cursor");
  Require(ConsumeLaneCommandAtSample(&cursor, 4u, &output) ==
              kLaneCursorCommandConsumed,
          "event could not be consumed at its exact sample");
}
static void TestRejectsOutOfBlockTimelineAtomically() {
  VoiceCommand input = Note(24u, kVoiceCommandNoteOn, 0u, 30u, 60u);
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(1u, &input, 1u, &schedule),
          "bounded schedule builder unexpectedly applied block length");
  LaneCommandCursor cursor;
  std::memset(&cursor, 0x5a, sizeof(cursor));
  LaneCommandCursor before = cursor;
  Require(!InitLaneCommandCursor(&schedule, 24u, &cursor),
          "event at block end accepted");
  Require(std::memcmp(&cursor, &before, sizeof(cursor)) == 0,
          "invalid cursor initialisation modified output");
}
static void TestEmptyTimelineAndCoincidentOrder() {
  LaneCommandSchedule empty = {};
  empty.polyphony = 1u;
  LaneCommandCursor cursor = {};
  Require(InitLaneCommandCursor(&empty, 24u, &cursor),
          "empty timeline rejected");
  VoiceCommand output = {};
  Require(ConsumeLaneCommandAtSample(&cursor, 0u, &output) ==
              kLaneCursorNoCommandAtSample &&
          LaneCommandCursorComplete(&cursor),
          "empty timeline did not remain complete");

  VoiceCommand input[] = {
    Note(9u, kVoiceCommandNoteOff, 0u, 1u, 60u),
    Strum(9u, 3u),
    Note(9u, kVoiceCommandNoteOn, 1u, 2u, 64u)
  };
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(2u, input, 3u, &schedule),
          "coincident timeline rejected");
  Require(InitLaneCommandCursor(&schedule, 24u, &cursor),
          "coincident cursor rejected");
  for (uint8_t i = 0u; i < 3u; ++i) {
    Require(ConsumeLaneCommandAtSample(&cursor, 9u, &output) ==
                kLaneCursorCommandConsumed &&
            output.kind == input[i].kind,
            "coincident event order changed");
  }
  Require(ConsumeLaneCommandAtSample(&cursor, 9u, &output) ==
              kLaneCursorNoCommandAtSample &&
          LaneCommandCursorComplete(&cursor),
          "coincident events were emitted more than once");
}
int main() {
  TestConsumesMergedEventsExactlyOnce();
  TestSkippedEventIsReported();
  TestRejectsOutOfBlockTimelineAtomically();
  TestEmptyTimelineAndCoincidentOrder();
  std::puts("Rings lane command cursor tests: PASS");
  return 0;
}
