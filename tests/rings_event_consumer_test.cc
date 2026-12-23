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
          commands[0].note == 60u && commands[1].note == 64u,
          "chord did not become two ordered voice commands");
  Require(allocator.voices[0].owned && allocator.voices[1].owned,
          "NOTE_ON did not commit complete owner group");

  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume strum");
  Require(count == 3u && commands[2].kind == kVoiceCommandStrum &&
          commands[2].sample_offset == 7u &&
          commands[2].trigger_mask == RIC_RINGS_STRUM_T1,
          "strum lost its sample position or source mask");

  Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume NOTE_OFF");
  Require(count == 5u && commands[3].kind == kVoiceCommandNoteOff &&
          commands[4].kind == kVoiceCommandNoteOff &&
          commands[3].sample_offset == 20u &&
          commands[3].voice == 0u && commands[4].voice == 1u,
          "NOTE_OFF did not release the complete chord");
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
          commands[2].sample_offset == 12u && commands[3].sample_offset == 12u,
          "release-all did not emit one OFF per owned voice");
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
          commands[4].sample_offset == 12u && commands[5].sample_offset == 12u,
          "bulk release did not emit sample-positioned OFFs");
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
void TestExplicitStealResetMarkerReachesDspCommand() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  for (uint16_t i = 0; i < 5u; ++i) {
    ric_rings_note_group_t note = {};
    note.sample_offset = static_cast<uint16_t>(i + 1u);
    note.owner_id = static_cast<uint16_t>(70u + i);
    note.kind = RIC_RINGS_NOTE_ON;
    note.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
    note.note_count = 1u;
    note.velocity = 100u;
    note.notes[0] = static_cast<uint8_t>(48u + i);
    Require(ric_rings_event_push_sequencer(&tx, &note),
            "stage single-note allocation for steal marker test");
  }
  Require(ric_rings_event_transaction_validate(&tx),
          "validate explicit-steal marker transaction");
  GroupAllocatorState allocator = {};
  Require(GroupAllocatorInit(&allocator, 4u),
          "init explicit-steal marker allocator");
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx, &cursor);
  VoiceCommand commands[8] = {};
  size_t count = 0u;
  for (size_t i = 0; i < 5u; ++i) {
    Require(ConsumeNextAction(tx, &cursor, &allocator, commands, 8u,
                              &count) == 1,
            "consume note in explicit-steal marker transaction");
  }
  Require(count == 5u, "expected five single-note commands");
  for (size_t i = 0; i < 4u; ++i) {
    Require(commands[i].reset_before_note_on == 0u,
            "free lane was incorrectly marked for reset");
  }
  Require(commands[4].kind == kVoiceCommandNoteOn &&
          commands[4].voice == 0u &&
          commands[4].reset_before_note_on == 1u,
          "oldest stolen lane was not marked for DSP reset");
  Require(allocator.voices[0].owned &&
          allocator.voices[0].owner_id == 74u &&
          allocator.voices[0].note == 52u,
          "allocator did not assign the stolen lane to the new owner");
}


void TestCAbiExportPreservesOwnerBatchAndResetFields() {
  VoiceCommand source[2] = {};
  source[0].sample_offset = 9u;
  source[0].owner_id = 123u;
  source[0].kind = kVoiceCommandNoteOn;
  source[0].source = RIC_RINGS_ABI_SOURCE_SEQUENCER;
  source[0].voice = 2u;
  source[0].note = 67u;
  source[0].velocity = 100u;
  source[0].batch_index = 0u;
  source[0].batch_count = 1u;
  source[0].batch_kind = kVoiceBatchNoteGroup;
  source[0].reset_before_note_on = 1u;
  ric_rings_voice_command_t output[2];
  std::memset(output, 0x5a, sizeof(output));
  Require(ExportVoiceCommands(source, 1u, output, 2u),
          "export stolen NOTE_ON through C ABI");
  Require(output[0].sample_offset == 9u && output[0].owner_id == 123u &&
          output[0].voice == 2u && output[0].note == 67u &&
          output[0].reset_before_note_on == 1u &&
          output[0].batch_index == 0u && output[0].batch_count == 1u &&
          output[0].batch_kind == RIC_RINGS_ABI_BATCH_NOTE_GROUP &&
          output[0].reserved[0] == 0u && output[0].reserved[1] == 0u,
          "C ABI export lost command metadata or nonzero reserved bytes");
  const ric_rings_voice_command_t before = output[0];
  source[0].reset_before_note_on = 1u;
  source[0].kind = kVoiceCommandNoteOff;
  Require(!ExportVoiceCommands(source, 1u, output, 2u),
          "C ABI export accepted reset marker on NOTE_OFF");
  Require(std::memcmp(&before, &output[0], sizeof(before)) == 0,
          "failed C ABI export partially modified destination");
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


void TestMarblesT1T3BecomeIndependentOneShotVoices() {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  ric_rings_note_group_t t1_on = {};
  ric_rings_note_group_t t1_off = {};
  ric_rings_note_group_t t3_on = {};
  ric_rings_note_group_t t3_off = {};
  const ric_rings_note_group_t* groups[] = {&t1_on, &t1_off, &t3_on, &t3_off};
  const uint8_t kinds[] = {RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_OFF,
                           RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_OFF};
  const uint16_t owners[] = {91u, 91u, 92u, 92u};
  for (size_t i = 0; i < 4u; ++i) {
    ric_rings_note_group_t& g = *const_cast<ric_rings_note_group_t*>(groups[i]);
    g.sample_offset = 12u;
    g.owner_id = owners[i];
    g.kind = kinds[i];
    g.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
    g.note_count = 1u;
    g.velocity = kinds[i] == RIC_RINGS_NOTE_ON ? 100u : 0u;
    g.notes[0] = 60u;
    Require(ric_rings_event_push_sequencer(&tx, &g),
            "stage separate Marbles trigger owner operation");
  }
  Require(ric_rings_event_transaction_validate(&tx),
          "validate simultaneous T1/T3 owner pairs");
  GroupAllocatorState allocator = {};
  Require(GroupAllocatorInit(&allocator, 4u), "init Marbles allocator");
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx, &cursor);
  VoiceCommand commands[8] = {};
  size_t count = 0u;
  Require(ConsumeTransaction(tx, &cursor, &allocator, commands, 8u, &count) == 1,
          "consume simultaneous Marbles one-shot transaction");
  Require(count == 4u, "T1/T3 did not produce four lane commands");
  Require(commands[0].kind == kVoiceCommandNoteOn &&
          commands[1].kind == kVoiceCommandNoteOff &&
          commands[2].kind == kVoiceCommandNoteOn &&
          commands[3].kind == kVoiceCommandNoteOff,
          "Marbles NOTE_ON/NOTE_OFF ordering changed");
  Require(commands[0].sample_offset == 12u && commands[1].sample_offset == 12u &&
          commands[2].sample_offset == 12u && commands[3].sample_offset == 12u,
          "Marbles sample offset was not preserved");
  Require(commands[0].owner_id == 91u && commands[1].owner_id == 91u &&
          commands[2].owner_id == 92u && commands[3].owner_id == 92u,
          "T1/T3 owner identities were coalesced or mismatched");
  Require(commands[0].voice != commands[2].voice &&
          commands[0].voice == commands[1].voice &&
          commands[2].voice == commands[3].voice,
          "T1/T3 did not receive independent, matching voice lanes");
  Require(commands[0].reset_before_note_on == 0u &&
          commands[2].reset_before_note_on == 0u &&
          commands[1].reset_before_note_on == 0u &&
          commands[3].reset_before_note_on == 0u,
          "ordinary one-shot commands unexpectedly requested DSP reset");
}

int main() {
  TestOrderedChordStrumAndRelease();
  TestMarblesT1T3BecomeIndependentOneShotVoices();
  TestCAbiExportPreservesOwnerBatchAndResetFields();
  TestOutputCapacityFailureIsAtomic();
  TestReleaseAllPreservesAllTails();
  TestMidiBulkReleaseUsesOriginalInputIdentity();
  TestExplicitStealResetMarkerReachesDspCommand();
  TestWholeTransactionSemanticFailureIsAtomic();
  TestWholeTransactionCapacityFailureIsAtomic();
  TestWholeTransactionSuccessAppendsAfterExistingOutput();
  std::puts("Rings transaction consumer chord/strum/release-all/MIDI tests: PASS");
  return 0;
}
