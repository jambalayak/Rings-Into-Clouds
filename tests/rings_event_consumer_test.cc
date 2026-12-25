// SPDX-License-Identifier: GPL-3.0-only
// Host tests for transaction-to-voice-command consumption.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "firmware/src/rings_event_consumer.h"
#include "firmware/src/rings_note_group_source.h"

namespace {
using namespace ric::rings_event;
void Require(bool ok, const char* message) {
  if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
ric_rings_note_group_t Group(uint8_t kind, uint16_t owner,
                             uint8_t a, uint8_t b) {
  ric_rings_note_group_t g = {};
  g.sample_offset = kind == RIC_RINGS_NOTE_ON ? 4u : 20u;
  g.owner_id = owner;
  g.kind = kind;
  g.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
  g.note_count = 2u;
  g.velocity = kind == RIC_RINGS_NOTE_OFF ? 0u : 100u;
  g.notes[0] = a; g.notes[1] = b;
  return g;
}
void TestChordSlideChangesCardinality() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx,32u);
  auto on = Group(RIC_RINGS_NOTE_ON,41u,60u,64u);
  auto expand = Group(RIC_RINGS_NOTE_CHORD_SLIDE,41u,64u,67u);
  expand.note_count=3u; expand.notes[2]=71u; expand.sample_offset=10u;
  auto shrink = Group(RIC_RINGS_NOTE_CHORD_SLIDE,41u,69u,0u);
  shrink.note_count=1u; shrink.sample_offset=20u;
  Require(ric_rings_event_push_sequencer(&tx,&on), "stage initial chord");
  Require(ric_rings_event_push_sequencer(&tx,&expand), "stage expanding slide");
  Require(ric_rings_event_push_sequencer(&tx,&shrink), "stage shrinking slide");
  Require(ric_rings_event_transaction_validate(&tx), "validate cardinality slides");
  GroupAllocatorState allocator = {};
  Require(GroupAllocatorInit(&allocator,4u), "init cardinality allocator");
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx,&cursor);
  VoiceCommand commands[12] = {};
  size_t count=0u;
  Require(ConsumeNextAction(tx,&cursor,&allocator,commands,12u,&count)==1 && count==2u,
          "consume initial chord");
  Require(ConsumeNextAction(tx,&cursor,&allocator,commands,12u,&count)==1 && count==4u,
          "consume expanding chord");
  unsigned pitch=0,onsets=0;
  for(size_t i=2;i<4;++i) {
    pitch += commands[i].kind==kVoiceCommandPitch;
    onsets += commands[i].kind==kVoiceCommandNoteOn;
    Require(commands[i].owner_id==41u && commands[i].sample_offset==10u &&
            commands[i].batch_count==2u && commands[i].batch_index==i-2,
            "expansion batch metadata");
  }
  Require(pitch==1u && onsets==1u,"expansion mixes pitch and onset");
  Require(ConsumeNextAction(tx,&cursor,&allocator,commands,12u,&count)==1 && count==7u,
          "consume shrinking chord");
  pitch=0; unsigned releases=0;
  for(size_t i=4;i<7;++i) {
    pitch += commands[i].kind==kVoiceCommandPitch;
    releases += commands[i].kind==kVoiceCommandNoteOff;
    Require(commands[i].owner_id==41u && commands[i].sample_offset==20u &&
            commands[i].batch_count==3u && commands[i].batch_index==i-4,
            "shrink batch metadata");
  }
  Require(pitch==1u && releases==2u,"shrink mixes pitch and releases");
  unsigned held=0,tails=0;
  for(unsigned i=0;i<4;++i) {
    if(allocator.voices[i].owned) {
      ++held;
      Require(allocator.voices[i].note==69u && allocator.voices[i].owner_id==41u,
              "remaining owner pitch");
    } else if(allocator.voices[i].tail_active) ++tails;
  }
  Require(held==1u && tails==2u,"shrink retains released tails");
}
void TestChordSlideRetainsCommonLane() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx,32u);
  auto on = Group(RIC_RINGS_NOTE_ON,41u,60u,64u);
  auto slide = Group(RIC_RINGS_NOTE_CHORD_SLIDE,41u,64u,67u);
  Require(ric_rings_event_push_sequencer(&tx,&on), "stage initial chord");
  Require(ric_rings_event_push_sequencer(&tx,&slide), "stage slide");
  Require(ric_rings_event_transaction_validate(&tx), "validate slide");
  GroupAllocatorState allocator = {};
  Require(GroupAllocatorInit(&allocator,4u), "init slide allocator");
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx,&cursor);
  VoiceCommand commands[8] = {};
  size_t count=0u;
  Require(ConsumeNextAction(tx,&cursor,&allocator,commands,8u,&count)==1,
          "consume initial chord");
  const uint32_t age=allocator.voices[0].age;
  Require(ConsumeNextAction(tx,&cursor,&allocator,commands,8u,&count)==1,
          "consume chord slide");
  Require(count==3u && commands[2].kind==kVoiceCommandPitch &&
          commands[2].voice==0u && commands[2].note==67u &&
          commands[2].sample_offset==20u && !commands[2].reset_before_note_on,
          "slide must retune only unmatched lane");
  Require(allocator.voices[0].age==age && allocator.voices[0].owner_id==41u &&
          allocator.voices[1].note==64u && allocator.voices[1].owner_id==41u,
          "slide must preserve owner and common pitch");
}
void TestOrderedChordStrumAndRelease() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  ric_rings_note_group_t on = Group(RIC_RINGS_NOTE_ON, 41u, 60u, 64u);
  ric_rings_note_group_t off = Group(RIC_RINGS_NOTE_OFF, 41u, 60u, 64u);
  Require(ric_rings_event_push_sequencer(&tx, &on), "stage chord NOTE_ON");
  Require(ric_rings_event_push_sequencer(&tx, &off), "stage chord NOTE_OFF");
  Require(ric_rings_event_push_strum(&tx, 7u, RIC_RINGS_STRUM_T1),
          "stage strum between note events");
  Require(ric_rings_event_transaction_validate(&tx), "validate transaction");

  GroupAllocatorState allocator = {};
  Require(GroupAllocatorInit(&allocator, 4u), "init allocator");
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx, &cursor);
  VoiceCommand commands[8] = {};
  size_t count = 0u;

  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume NOTE_ON");
  Require(count == 2u && commands[0].sample_offset == 4u &&
          commands[1].sample_offset == 4u &&
          commands[0].kind == kVoiceCommandNoteOn &&
          commands[1].kind == kVoiceCommandNoteOn &&
          commands[0].voice == 0u && commands[1].voice == 1u &&
          commands[0].note == 60u && commands[1].note == 64u &&
          commands[0].batch_kind == kVoiceBatchNoteGroup &&
          commands[1].batch_kind == kVoiceBatchNoteGroup &&
          commands[0].batch_count == 2u && commands[1].batch_count == 2u &&
          commands[0].batch_index == 0u && commands[1].batch_index == 1u,
          "chord did not become one complete ordered note-group batch");
  Require(allocator.voices[0].owned && allocator.voices[1].owned,
          "NOTE_ON did not commit complete owner group");

  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume strum");
  Require(count == 3u && commands[2].kind == kVoiceCommandStrum &&
          commands[2].sample_offset == 7u &&
          commands[2].trigger_mask == RIC_RINGS_STRUM_T1 &&
          commands[2].batch_kind == kVoiceBatchStrum &&
          commands[2].batch_count == 1u && commands[2].batch_index == 0u,
          "strum lost its sample position, source mask or singleton batch");

  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume NOTE_OFF");
  Require(count == 5u && commands[3].kind == kVoiceCommandNoteOff &&
          commands[4].kind == kVoiceCommandNoteOff &&
          commands[3].sample_offset == 20u &&
          commands[3].voice == 0u && commands[4].voice == 1u &&
          commands[3].batch_kind == kVoiceBatchNoteGroup &&
          commands[4].batch_kind == kVoiceBatchNoteGroup &&
          commands[3].batch_count == 2u && commands[4].batch_count == 2u &&
          commands[3].batch_index == 0u && commands[4].batch_index == 1u,
          "NOTE_OFF did not release the complete chord as one batch");
  Require(!allocator.voices[0].owned && !allocator.voices[1].owned &&
          allocator.voices[0].tail_active && allocator.voices[1].tail_active,
          "NOTE_OFF failed to preserve DSP tail occupancy");
  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 0,
          "consumer did not stop at end of transaction");
}
void TestOutputCapacityFailureIsAtomic() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  ric_rings_note_group_t on = Group(RIC_RINGS_NOTE_ON, 42u, 48u, 55u);
  Require(ric_rings_event_push_sequencer(&tx, &on), "stage capacity chord");
  Require(ric_rings_event_transaction_validate(&tx), "validate capacity transaction");
  GroupAllocatorState allocator = {};
  Require(GroupAllocatorInit(&allocator, 4u), "init capacity allocator");
  const GroupAllocatorState before_allocator = allocator;
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx, &cursor);
  const ric_rings_event_cursor_t before_cursor = cursor;
  VoiceCommand commands[1] = {};
  size_t count = 0u;
  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 1u, &count) == -1,
          "insufficient output capacity was accepted");
  Require(std::memcmp(&allocator, &before_allocator, sizeof(allocator)) == 0 &&
          std::memcmp(&cursor, &before_cursor, sizeof(cursor)) == 0 &&
          count == 0u,
          "capacity failure partially committed consumer state");
}

void TestReleaseAllPreservesAllTails() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  ric_rings_note_group_t on = Group(RIC_RINGS_NOTE_ON, 51u, 60u, 67u);
  Require(ric_rings_event_push_sequencer(&tx, &on), "stage release-all chord");
  ric_rings_event_request_release_all_at(&tx, 12u);
  Require(ric_rings_event_transaction_validate(&tx), "validate release-all transaction");
  GroupAllocatorState allocator = {};
  Require(GroupAllocatorInit(&allocator, 4u), "init release-all allocator");
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx, &cursor);
  VoiceCommand commands[8] = {};
  size_t count = 0u;
  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume release-all chord NOTE_ON");
  Require(count == 2u, "release-all setup chord allocation");
  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume release-all");
  Require(count == 4u && commands[2].kind == kVoiceCommandNoteOff &&
          commands[3].kind == kVoiceCommandNoteOff &&
          commands[2].sample_offset == 12u && commands[3].sample_offset == 12u &&
          commands[2].batch_kind == kVoiceBatchReleaseAll &&
          commands[3].batch_kind == kVoiceBatchReleaseAll &&
          commands[2].batch_count == 2u && commands[3].batch_count == 2u &&
          commands[2].batch_index == 0u && commands[3].batch_index == 1u,
          "release-all did not emit one atomic OFF batch per owned voice");
  for (size_t i = 0; i < 2u; ++i)
    Require(!allocator.voices[i].owned && allocator.voices[i].tail_active,
            "release-all cleared audible tail occupancy");
}
void TestMidiBulkReleaseUsesOriginalInputIdentity() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  const uint8_t chord_a[2] = {60u, 64u};
  const uint8_t chord_b[2] = {67u, 71u};
  ric_rings_note_group_t a = {};
  ric_rings_note_group_t b = {};
  Require(ric_rings_note_group_build_midi(&a, 32u, 3u, RIC_RINGS_NOTE_ON,
              0u, 0u, 100u, chord_a, 2u), "build channel-zero MIDI chord");
  Require(ric_rings_note_group_build_midi(&b, 32u, 5u, RIC_RINGS_NOTE_ON,
              1u, 0u, 100u, chord_b, 2u), "build channel-one MIDI chord");
  Require(ric_rings_event_push_midi(&tx, &a), "stage channel-zero MIDI chord");
  Require(ric_rings_event_push_midi(&tx, &b), "stage channel-one MIDI chord");
  uint8_t mask[RIC_RINGS_MIDI_OWNER_MASK_BYTES] = {};
  Require(ric_rings_midi_owner_mask_set(mask, 0u), "set original MIDI note mask");
  ric_rings_midi_bulk_release_t release = {};
  Require(ric_rings_midi_bulk_release_build(&release, 32u, 12u, 0u, mask),
          "build channel-zero bulk release");
  Require(ric_rings_event_push_midi_bulk_release(&tx, &release),
          "stage channel-zero bulk release");
  Require(ric_rings_event_transaction_validate(&tx),
          "validate MIDI bulk-release transaction");
  GroupAllocatorState allocator = {};
  Require(GroupAllocatorInit(&allocator, 4u), "init MIDI bulk allocator");
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx, &cursor);
  VoiceCommand commands[8] = {};
  size_t count = 0u;
  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume first MIDI chord");
  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume second MIDI chord");
  Require(count == 4u, "MIDI chord allocation count");
  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume MIDI bulk release");
  Require(count == 6u && commands[4].kind == kVoiceCommandNoteOff &&
          commands[5].kind == kVoiceCommandNoteOff &&
          commands[4].sample_offset == 12u && commands[5].sample_offset == 12u &&
          commands[4].batch_kind == kVoiceBatchMidiRelease &&
          commands[5].batch_kind == kVoiceBatchMidiRelease &&
          commands[4].batch_count == 2u && commands[5].batch_count == 2u &&
          commands[4].batch_index == 0u && commands[5].batch_index == 1u,
          "bulk release did not emit one sample-positioned atomic OFF batch");
  Require(!allocator.voices[0].owned && !allocator.voices[1].owned &&
          allocator.voices[0].tail_active && allocator.voices[1].tail_active,
          "bulk release did not release channel-zero chord with tails");
  Require(allocator.voices[2].owned && allocator.voices[3].owned &&
          allocator.voices[2].owner_id == ric_rings_midi_owner_id(1u, 0u) &&
          allocator.voices[3].owner_id == ric_rings_midi_owner_id(1u, 0u),
          "bulk release incorrectly released another MIDI channel");
}
void TestWholeTransactionCapacityFailureIsAtomic() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  ric_rings_note_group_t on = Group(RIC_RINGS_NOTE_ON, 62u, 60u, 64u);
  Require(ric_rings_event_push_sequencer(&tx, &on),
          "stage transaction-capacity chord");
  Require(ric_rings_event_transaction_validate(&tx),
          "validate transaction-capacity transaction");
  GroupAllocatorState allocator = {};
  Require(GroupAllocatorInit(&allocator, 4u),
          "init transaction-capacity allocator");
  const GroupAllocatorState before_allocator = allocator;
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx, &cursor);
  const ric_rings_event_cursor_t before_cursor = cursor;
  VoiceCommand output[2] = {};
  std::memset(output, 0x6b, sizeof(output));
  VoiceCommand before_output[2];
  std::memcpy(before_output, output, sizeof(output));
  size_t count = 1u;
  Require(ConsumeTransaction(tx, &cursor, &allocator, output, 2u, &count) == -1,
          "whole transaction exceeding remaining output capacity was accepted");
  Require(std::memcmp(&allocator, &before_allocator, sizeof(allocator)) == 0 &&
          std::memcmp(&cursor, &before_cursor, sizeof(cursor)) == 0 &&
          count == 1u &&
          std::memcmp(output, before_output, sizeof(output)) == 0,
          "whole-transaction capacity failure partially committed caller state/output");
}
void TestWholeTransactionSuccessAppendsAfterExistingOutput() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  ric_rings_note_group_t on = Group(RIC_RINGS_NOTE_ON, 63u, 52u, 59u);
  Require(ric_rings_event_push_sequencer(&tx, &on),
          "stage successful transaction chord");
  Require(ric_rings_event_transaction_validate(&tx),
          "validate successful transaction");
  GroupAllocatorState allocator = {};
  Require(GroupAllocatorInit(&allocator, 4u),
          "init successful transaction allocator");
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx, &cursor);
  VoiceCommand output[3] = {};
  std::memset(output, 0x3c, sizeof(output));
  const VoiceCommand prefix = output[0];
  size_t count = 1u;
  Require(ConsumeTransaction(tx, &cursor, &allocator, output, 3u, &count) == 1,
          "consume valid complete transaction");
  Require(count == 3u && std::memcmp(&output[0], &prefix, sizeof(prefix)) == 0,
          "successful transaction did not preserve existing output prefix");
  Require(output[1].kind == kVoiceCommandNoteOn &&
          output[2].kind == kVoiceCommandNoteOn &&
          output[1].sample_offset == 4u && output[2].sample_offset == 4u &&
          output[1].note == 52u && output[2].note == 59u,
          "successful transaction did not append complete chord commands");
  Require(allocator.voices[0].owned && allocator.voices[1].owned,
          "successful transaction did not commit allocator ownership");
  Require(ConsumeNextAction(tx, &cursor, &allocator, output, 3u, &count) == 0,
          "successful transaction did not advance cursor to end");
}
}
void TestWholeTransactionSemanticFailureIsAtomic() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  ric_rings_note_group_t first = Group(RIC_RINGS_NOTE_ON, 61u, 60u, 64u);
  ric_rings_note_group_t duplicate = Group(RIC_RINGS_NOTE_ON, 61u, 67u, 71u);
  Require(ric_rings_event_push_sequencer(&tx, &first), "stage first owner chord");
  Require(ric_rings_event_push_sequencer(&tx, &duplicate), "stage duplicate owner chord");
  Require(ric_rings_event_transaction_validate(&tx), "validate duplicate-owner transaction");
  GroupAllocatorState allocator = {};
  Require(GroupAllocatorInit(&allocator, 4u), "init transaction atomicity allocator");
  const GroupAllocatorState before_allocator = allocator;
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx, &cursor);
  const ric_rings_event_cursor_t before_cursor = cursor;
  VoiceCommand output[8] = {};
  std::memset(output, 0x5a, sizeof(output));
  VoiceCommand before_output[8];
  std::memcpy(before_output, output, sizeof(output));
  size_t count = 0u;
  Require(ConsumeTransaction(tx, &cursor, &allocator, output, 8u, &count) == -1,
          "semantically invalid whole transaction was accepted");
  Require(std::memcmp(&allocator, &before_allocator, sizeof(allocator)) == 0 &&
          std::memcmp(&cursor, &before_cursor, sizeof(cursor)) == 0 && count == 0u &&
          std::memcmp(output, before_output, sizeof(output)) == 0,
          "whole-transaction failure partially committed caller state/output");
}

void TestPitchTransactionChronology() {
  for (unsigned mode = 0u; mode < 3u; ++mode) {
    ric_rings_event_transaction_t tx = {};
    ric_rings_event_transaction_init(&tx, 32u);
    auto on = Group(RIC_RINGS_NOTE_ON, 91u, 60u, 0u);
    on.note_count = 1u;
    auto pitch = on; pitch.kind = RIC_RINGS_NOTE_PITCH;
    pitch.velocity = 0u; pitch.sample_offset = 7u; pitch.notes[0] = 67u;
    auto trigger = pitch; trigger.kind = RIC_RINGS_NOTE_RETRIGGER;
    trigger.velocity = 100u;
    if (mode == 2u) pitch.owner_id++;
    // In reversed case RETRIGGER still addresses the current pitch.
    if (mode == 1u) trigger.notes[0] = 60u;
    Require(ric_rings_event_push_sequencer(&tx, &on), "stage singleton");
    if (mode == 1u)
      Require(ric_rings_event_push_sequencer(&tx, &trigger), "stage early trigger");
    Require(ric_rings_event_push_sequencer(&tx, &pitch), "stage pitch");
    if (mode == 0u)
      Require(ric_rings_event_push_sequencer(&tx, &trigger), "stage coincident trigger");
    Require(ric_rings_event_transaction_validate(&tx), "validate pitch plan");
    GroupAllocatorState allocator = {};
    Require(GroupAllocatorInit(&allocator, 2u), "pitch allocator init");
    const auto before_allocator = allocator;
    ric_rings_event_cursor_t cursor = {};
    ric_rings_event_cursor_init(&tx, &cursor);
    const auto before_cursor = cursor;
    VoiceCommand output[4]; std::memset(output, 0x5a, sizeof(output));
    VoiceCommand before[4]; std::memcpy(before, output, sizeof(before));
    size_t count = 0u;
    const int status = ConsumeTransaction(tx, &cursor, &allocator, output, 4u, &count);
    if (mode == 0u) {
      Require(status == 1 && count == 3u &&
              output[1].kind == kVoiceCommandPitch && output[1].note == 67u &&
              output[1].velocity == 0u && output[1].reset_before_note_on == 0u &&
              output[1].voice == output[0].voice &&
              output[2].kind == kVoiceCommandRetrigger &&
              output[1].sample_offset == output[2].sample_offset,
              "pitch-only group lost identity, ordering or no-trigger semantics");
      Require(allocator.voices[0].note == 67u && !allocator.voices[1].owned,
              "pitch-only group changed lane ownership");
    } else {
      Require(status == -1 && count == 0u &&
              std::memcmp(&allocator, &before_allocator, sizeof(allocator)) == 0 &&
              std::memcmp(&cursor, &before_cursor, sizeof(cursor)) == 0 &&
              std::memcmp(output, before, sizeof(output)) == 0,
              "invalid pitch plan partially mutated consumer state");
    }
  }
}

int main() {
  TestPitchTransactionChronology();
  TestChordSlideChangesCardinality();
  TestChordSlideRetainsCommonLane();
  TestOrderedChordStrumAndRelease();
  TestOutputCapacityFailureIsAtomic();
  TestReleaseAllPreservesAllTails();
  TestMidiBulkReleaseUsesOriginalInputIdentity();
  TestWholeTransactionSemanticFailureIsAtomic();
  TestWholeTransactionCapacityFailureIsAtomic();
  TestWholeTransactionSuccessAppendsAfterExistingOutput();
  std::puts("Rings transaction consumer chord/strum/release-all/MIDI tests: PASS");
  return 0;
}
