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
  c.batch_kind = kVoiceBatchNoteGroup;
  return c;
}
static VoiceCommand Strum(uint16_t offset, uint8_t mask) {
  VoiceCommand c = {};
  c.sample_offset = offset; c.kind = kVoiceCommandStrum;
  c.voice = kGlobalCommandVoice; c.trigger_mask = mask;
  c.batch_index = 0u; c.batch_count = 1u;
  c.batch_kind = kVoiceBatchStrum;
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
static void TestBatchCursorIsAllOrNothing() {
  VoiceCommand input[] = {
    Note(6u, kVoiceCommandNoteOn, 0u, 77u, 60u),
    Note(6u, kVoiceCommandNoteOn, 1u, 77u, 64u),
    Note(6u, kVoiceCommandNoteOn, 2u, 77u, 67u)
  };
  for (uint8_t i = 0u; i < 3u; ++i) {
    input[i].batch_index = i;
    input[i].batch_count = 3u;
  }
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(4u, input, 3u, &schedule),
          "atomic chord schedule rejected");
  LaneCommandCursor cursor = {};
  Require(InitLaneCommandCursor(&schedule, 16u, &cursor),
          "atomic chord cursor init failed");
  VoiceCommand output[3] = {};
  uint8_t count = 91u;
  Require(ConsumeLaneCommandBatchAtSample(&cursor, 6u, output, 2u, &count) ==
              kLaneCursorInvalid && cursor.next_index == 0u && count == 91u,
          "undersized batch output partially consumed chord");
  Require(ConsumeLaneCommandBatchAtSample(&cursor, 6u, output, 3u, &count) ==
              kLaneCursorCommandConsumed && count == 3u &&
              cursor.next_index == 3u,
          "complete chord batch was not consumed atomically");
  for (uint8_t i = 0u; i < 3u; ++i)
    Require(output[i].batch_index == i && output[i].batch_count == 3u &&
            output[i].sample_offset == 6u,
            "atomic chord metadata or sample position changed");
}
static void TestCursorRejectsUnknownBatchKindBeforeInitialising() {
  LaneCommandSchedule schedule = {};
  schedule.polyphony = 1u;
  schedule.ordered_count = 1u;
  schedule.ordered[0] = Note(5u, kVoiceCommandNoteOn, 0u, 92u, 60u);
  schedule.ordered[0].batch_kind = 0xffu;
  LaneCommandCursor cursor;
  std::memset(&cursor, 0x3c, sizeof(cursor));
  const LaneCommandCursor before = cursor;
  Require(!InitLaneCommandCursor(&schedule, 24u, &cursor),
          "unknown batch kind accepted by cursor initialisation");
  Require(std::memcmp(&cursor, &before, sizeof(cursor)) == 0,
          "unknown batch kind changed cursor output");
}
static void TestCursorRejectsMalformedBatchBeforeInitialising() {
  LaneCommandSchedule schedule = {};
  schedule.polyphony = 2u;
  schedule.ordered_count = 1u;
  schedule.ordered[0] = Note(5u, kVoiceCommandNoteOn, 0u, 91u, 60u);
  schedule.ordered[0].batch_count = 2u;
  LaneCommandCursor cursor;
  std::memset(&cursor, 0x6b, sizeof(cursor));
  const LaneCommandCursor before = cursor;
  Require(!InitLaneCommandCursor(&schedule, 24u, &cursor),
          "truncated batch accepted by cursor initialisation");
  Require(std::memcmp(&cursor, &before, sizeof(cursor)) == 0,
          "malformed batch changed cursor output");
}
static void TestPitchMetadata() {
  VoiceCommand pitch = Note(7u, kVoiceCommandPitch, 1u, 42u, 67u);
  pitch.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
  pitch.velocity = 0u;
  LaneCommandSchedule schedule = {};
  Require(BuildLaneCommandSchedule(2u, &pitch, 1u, &schedule),
          "valid pitch-only command rejected");
  LaneCommandCursor cursor = {};
  Require(InitLaneCommandCursor(&schedule, 24u, &cursor),
          "valid pitch-only cursor rejected");
  VoiceCommand consumed = {};
  Require(ConsumeLaneCommandAtSample(&cursor, 7u, &consumed) ==
              kLaneCursorCommandConsumed && consumed.note == 67u &&
              consumed.kind == kVoiceCommandPitch,
          "pitch command changed in sample cursor");
  for (unsigned field = 0u; field < 5u; ++field) {
    VoiceCommand bad = pitch;
    switch (field) {
      case 0u: bad.source = RIC_RINGS_NOTE_SOURCE_MIDI; break;
      case 1u: bad.velocity = 1u; break;
      case 2u: bad.trigger_mask = 1u; break;
      case 3u: bad.reset_before_note_on = 1u; break;
      case 4u: bad.batch_kind = kVoiceBatchReleaseAll; break;
    }
    LaneCommandSchedule unchanged = schedule;
    Require(!BuildLaneCommandSchedule(2u, &bad, 1u, &unchanged) &&
                std::memcmp(&unchanged, &schedule, sizeof(schedule)) == 0,
            "malformed pitch command did not fail atomically");
    unchanged.ordered[0] = bad;
    LaneCommandCursor before = cursor;
    Require(!InitLaneCommandCursor(&unchanged, 24u, &cursor) &&
                std::memcmp(&cursor, &before, sizeof(cursor)) == 0,
            "malformed pitch cursor did not fail atomically");
  }
}
int main() {
  TestPitchMetadata();
  TestConsumesMergedEventsExactlyOnce();
  TestSkippedEventIsReported();
  TestRejectsOutOfBlockTimelineAtomically();
  TestEmptyTimelineAndCoincidentOrder();
  TestBatchCursorIsAllOrNothing();
  TestCursorRejectsMalformedBatchBeforeInitialising();
  TestCursorRejectsUnknownBatchKindBeforeInitialising();
  std::puts("Rings lane command cursor tests: PASS");
  return 0;
}
