/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "rings_event_abi_adapter.h"
#include "rings_note_group_source.h"
#include "rings_seq_event_producer.h"

static int failures;
static uint32_t g_tail_drained[4] = {};
static int32_t g_tail_status[4] = {};
extern "C" int32_t ric_rings_voice_tail_drained(uint32_t voice,
                                                  uint32_t* drained) {
  if (voice >= 4u || !drained || g_tail_status[voice] != 0) return -1;
  *drained = g_tail_drained[voice];
  return 0;
}

#define CHECK(x) do { if (!(x)) { \
  printf("FAIL %d: %s\\n", __LINE__, #x); ++failures; \
} } while (0)

static void test_note_group_to_public_abi(void) {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_cursor_t cursor = {};
  ric::rings_event::GroupAllocatorState allocator = {};
  ric::rings_event::TransactionAbiScratch scratch = {};
  size_t count = 0u;
  const uint8_t notes[] = {60u, 64u};
  ric_rings_note_group_t group = {};

  ric_rings_event_transaction_init(&tx, 64u);
  CHECK(ric::rings_event::GroupAllocatorInit(&allocator, 2u));
  CHECK(ric_rings_note_group_build(&group, 64u, 3u, RIC_RINGS_NOTE_ON,
      RIC_RINGS_NOTE_SOURCE_SEQUENCER, 42u, 100u, notes, 2u));
  CHECK(ric_rings_event_push_sequencer(&tx, &group));
  CHECK(ric_rings_event_transaction_validate(&tx));
  ric_rings_event_cursor_init(&tx, &cursor);

  CHECK(ric::rings_event::BuildAbiCommandsFromTransaction(
      tx, &cursor, &allocator, &scratch, &count));
  CHECK(count == 2u);
  CHECK(scratch.abi[0].sample_offset == 3u && scratch.abi[1].sample_offset == 3u);
  CHECK(scratch.abi[0].owner_id == 42u && scratch.abi[1].owner_id == 42u);
  CHECK(scratch.abi[0].kind == RIC_RINGS_ABI_NOTE_ON &&
        scratch.abi[1].kind == RIC_RINGS_ABI_NOTE_ON);
  CHECK(scratch.abi[0].voice == 0u && scratch.abi[1].voice == 1u);
  CHECK(scratch.abi[0].batch_index == 0u && scratch.abi[1].batch_index == 1u);
  CHECK(scratch.abi[0].batch_count == 2u && scratch.abi[1].batch_count == 2u);
  CHECK(scratch.abi[0].batch_kind == RIC_RINGS_ABI_BATCH_NOTE_GROUP);
  CHECK(scratch.abi[1].batch_kind == RIC_RINGS_ABI_BATCH_NOTE_GROUP);
  CHECK(scratch.abi[0].reset_before_note_on == 0u);
  CHECK(scratch.abi[0].reserved[0] == 0u && scratch.abi[0].reserved[1] == 0u);
}

static void test_off_uses_saved_owner_voice_mapping(void) {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_cursor_t cursor = {};
  ric::rings_event::GroupAllocatorState allocator = {};
  ric::rings_event::TransactionAbiScratch scratch = {};
  size_t count = 0u;
  const uint8_t notes[] = {60u, 64u};
  ric_rings_note_group_t group = {};

  ric::rings_event::GroupAllocatorInit(&allocator, 2u);
  ric_rings_event_transaction_init(&tx, 64u);
  ric_rings_note_group_build(&group, 64u, 1u, RIC_RINGS_NOTE_ON,
      RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR, 7u, 90u, notes, 2u);
  ric_rings_event_push_arp(&tx, &group);
  ric_rings_event_transaction_validate(&tx);
  ric_rings_event_cursor_init(&tx, &cursor);
  CHECK(ric::rings_event::BuildAbiCommandsFromTransaction(
      tx, &cursor, &allocator, &scratch, &count));
  CHECK(count == 2u);

  ric_rings_event_transaction_init(&tx, 64u);
  ric_rings_note_group_build(&group, 64u, 19u, RIC_RINGS_NOTE_OFF,
      RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR, 7u, 0u, notes, 2u);
  ric_rings_event_push_arp(&tx, &group);
  ric_rings_event_transaction_validate(&tx);
  ric_rings_event_cursor_init(&tx, &cursor);
  count = 0u;
  CHECK(ric::rings_event::BuildAbiCommandsFromTransaction(
      tx, &cursor, &allocator, &scratch, &count));
  CHECK(count == 2u);
  CHECK(scratch.abi[0].kind == RIC_RINGS_ABI_NOTE_OFF &&
        scratch.abi[1].kind == RIC_RINGS_ABI_NOTE_OFF);
  CHECK(scratch.abi[0].voice == 0u && scratch.abi[1].voice == 1u);
  CHECK(scratch.abi[0].batch_kind == RIC_RINGS_ABI_BATCH_NOTE_GROUP);
}

static void test_rejects_global_strum_without_committing(void) {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_cursor_t cursor = {};
  ric::rings_event::GroupAllocatorState allocator = {};
  ric::rings_event::TransactionAbiScratch scratch = {};
  ric_rings_event_cursor_t cursor_before;
  ric::rings_event::GroupAllocatorState allocator_before;
  size_t count = 0u;

  ric::rings_event::GroupAllocatorInit(&allocator, 2u);
  ric_rings_event_transaction_init(&tx, 64u);
  CHECK(ric_rings_event_push_strum(&tx, 11u, RIC_RINGS_STRUM_T1));
  CHECK(ric_rings_event_transaction_validate(&tx));
  ric_rings_event_cursor_init(&tx, &cursor);
  cursor_before = cursor;
  allocator_before = allocator;
  CHECK(!ric::rings_event::BuildAbiCommandsFromTransaction(
      tx, &cursor, &allocator, &scratch, &count));
  CHECK(count == 0u);
  CHECK(memcmp(&cursor, &cursor_before, sizeof(cursor)) == 0);
  CHECK(memcmp(&allocator, &allocator_before, sizeof(allocator)) == 0);
}

static void test_allocator_failure_is_atomic(void) {
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_cursor_t cursor = {};
  ric::rings_event::GroupAllocatorState allocator = {};
  ric::rings_event::TransactionAbiScratch scratch = {};
  ric_rings_event_cursor_t cursor_before;
  ric::rings_event::GroupAllocatorState allocator_before;
  size_t count = 77u;
  const uint8_t notes[] = {60u, 64u};
  ric_rings_note_group_t group = {};

  ric::rings_event::GroupAllocatorInit(&allocator, 1u);
  ric_rings_event_transaction_init(&tx, 64u);
  ric_rings_note_group_build(&group, 64u, 4u, RIC_RINGS_NOTE_ON,
      RIC_RINGS_NOTE_SOURCE_SEQUENCER, 8u, 100u, notes, 2u);
  ric_rings_event_push_sequencer(&tx, &group);
  ric_rings_event_transaction_validate(&tx);
  ric_rings_event_cursor_init(&tx, &cursor);
  cursor_before = cursor;
  allocator_before = allocator;
  CHECK(!ric::rings_event::BuildAbiCommandsFromTransaction(
      tx, &cursor, &allocator, &scratch, &count));
  CHECK(count == 77u);
  CHECK(memcmp(&cursor, &cursor_before, sizeof(cursor)) == 0);
  CHECK(memcmp(&allocator, &allocator_before, sizeof(allocator)) == 0);
}


static void test_dsp_tail_confirmation_gates_allocator_reuse(void) {
  ric::rings_event::GroupAllocatorState allocator = {};
  ric::rings_event::GroupAllocation allocation = {};
  const uint8_t notes[] = {60u, 64u};
  ric_rings_note_group_t group = {};
  CHECK(ric::rings_event::GroupAllocatorInit(&allocator, 2u));
  CHECK(ric_rings_note_group_build(&group, 64u, 0u, RIC_RINGS_NOTE_ON,
      RIC_RINGS_NOTE_SOURCE_SEQUENCER, 99u, 100u, notes, 2u));
  CHECK(ric::rings_event::GroupAllocatorApplyGroup(
      &allocator, group, 64u, &allocation));
  CHECK(ric_rings_note_group_build(&group, 64u, 20u, RIC_RINGS_NOTE_OFF,
      RIC_RINGS_NOTE_SOURCE_SEQUENCER, 99u, 0u, notes, 2u));
  CHECK(ric::rings_event::GroupAllocatorApplyGroup(
      &allocator, group, 64u, &allocation));
  CHECK(allocator.voices[0].tail_active && allocator.voices[1].tail_active);

  g_tail_drained[0] = 1u; g_tail_drained[1] = 0u;
  g_tail_status[0] = g_tail_status[1] = 0;
  CHECK(ric::rings_event::GroupAllocatorMarkDspDrainedLanes(&allocator));
  CHECK(!allocator.voices[0].tail_active && allocator.voices[1].tail_active);

  g_tail_status[1] = -1;
  CHECK(!ric::rings_event::GroupAllocatorMarkDspDrainedLanes(&allocator));
  CHECK(allocator.voices[1].tail_active);
  g_tail_status[1] = 0; g_tail_drained[1] = 1u;
  CHECK(ric::rings_event::GroupAllocatorMarkDspDrainedLanes(&allocator));
  CHECK(!allocator.voices[1].tail_active);
}

static void test_pitch_group_to_public_abi(void) {
  using namespace ric::rings_event;
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx, 32u);
  GroupAllocatorState allocator = {};
  CHECK(GroupAllocatorInit(&allocator, 2u));
  ric_rings_note_group_t on = {};
  on.owner_id = 71u; on.kind = RIC_RINGS_NOTE_ON;
  on.source = RIC_RINGS_NOTE_SOURCE_SEQUENCER;
  on.note_count = 1u; on.velocity = 100u; on.notes[0] = 60u;
  auto pitch = on; pitch.kind = RIC_RINGS_NOTE_PITCH;
  pitch.velocity = 0u; pitch.sample_offset = 7u; pitch.notes[0] = 67u;
  CHECK(ric_rings_event_push_sequencer(&tx, &on));
  CHECK(ric_rings_event_push_sequencer(&tx, &pitch));
  CHECK(ric_rings_event_transaction_validate(&tx));
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx, &cursor);
  TransactionAbiScratch scratch = {};
  size_t count = 0;
  CHECK(BuildAbiCommandsFromTransaction(tx, &cursor, &allocator, &scratch, &count));
  CHECK(count == 2u && scratch.abi[1].kind == RIC_RINGS_ABI_PITCH &&
        scratch.abi[1].sample_offset == 7u && scratch.abi[1].owner_id == 71u &&
        scratch.abi[1].note == 67u && scratch.abi[1].velocity == 0u &&
        scratch.abi[1].reset_before_note_on == 0u &&
        scratch.abi[1].trigger_mask == 0u && scratch.abi[1].voice == 0u);
  CHECK(allocator.voices[0].note == 67u && !allocator.voices[1].owned);
}

static void test_mixed_slide_to_public_abi(void) {
  using namespace ric::rings_event;
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx,64u);
  GroupAllocatorState allocator = {};
  CHECK(GroupAllocatorInit(&allocator,4u));
  const uint8_t initial[]={60u,64u}, expanded[]={64u,67u,71u}, reduced[]={69u};
  ric_rings_note_group_t group = {};
  CHECK(ric_rings_note_group_build(&group,64u,1u,RIC_RINGS_NOTE_ON,
      RIC_RINGS_NOTE_SOURCE_SEQUENCER,42u,100u,initial,2u));
  CHECK(ric_rings_event_push_sequencer(&tx,&group));
  CHECK(ric_rings_note_group_build(&group,64u,10u,RIC_RINGS_NOTE_CHORD_SLIDE,
      RIC_RINGS_NOTE_SOURCE_SEQUENCER,42u,100u,expanded,3u));
  CHECK(ric_rings_event_push_sequencer(&tx,&group));
  CHECK(ric_rings_note_group_build(&group,64u,20u,RIC_RINGS_NOTE_CHORD_SLIDE,
      RIC_RINGS_NOTE_SOURCE_SEQUENCER,42u,100u,reduced,1u));
  CHECK(ric_rings_event_push_sequencer(&tx,&group));
  CHECK(ric_rings_event_transaction_validate(&tx));
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx,&cursor);
  TransactionAbiScratch scratch = {};
  size_t count=0u;
  CHECK(BuildAbiCommandsFromTransaction(tx,&cursor,&allocator,&scratch,&count));
  CHECK(count==7u);
  if(count!=7u) return;
  unsigned pitches=0,onsets=0,releases=0;
  for(unsigned i=2;i<7;++i) {
    const auto& cmd=scratch.abi[i];
    CHECK(cmd.owner_id==42u && cmd.sample_offset==(i<4?10u:20u));
    CHECK(cmd.batch_count==(i<4?2u:3u) && cmd.batch_index==(i<4?i-2u:i-4u));
    if(cmd.kind==RIC_RINGS_ABI_PITCH) {
      ++pitches; CHECK(cmd.velocity==0u && !cmd.reset_before_note_on);
    } else if(cmd.kind==RIC_RINGS_ABI_NOTE_ON) {
      ++onsets; CHECK(i<4 && cmd.velocity==100u);
    } else if(cmd.kind==RIC_RINGS_ABI_NOTE_OFF) {
      ++releases; CHECK(i>=4 && cmd.velocity==0u);
    }
  }
  CHECK(pitches==2u && onsets==1u && releases==2u);
}

static void test_slide_capacity_failure_is_atomic(void) {
  using namespace ric::rings_event;
  GroupAllocatorState allocator = {};
  CHECK(GroupAllocatorInit(&allocator,2u));
  ric_rings_note_group_t group = {};
  GroupAllocation allocation = {};
  const uint8_t held[]={60u}, other[]={72u}, expanded[]={62u,67u};
  CHECK(ric_rings_note_group_build(&group,64u,0u,RIC_RINGS_NOTE_ON,
      RIC_RINGS_NOTE_SOURCE_SEQUENCER,42u,100u,held,1u));
  CHECK(GroupAllocatorApplyGroup(&allocator,group,64u,&allocation));
  CHECK(ric_rings_note_group_build(&group,64u,0u,RIC_RINGS_NOTE_ON,
      RIC_RINGS_NOTE_SOURCE_MIDI,43u,100u,other,1u));
  CHECK(GroupAllocatorApplyGroup(&allocator,group,64u,&allocation));
  ric_rings_event_transaction_t tx = {};
  ric_rings_event_transaction_init(&tx,64u);
  CHECK(ric_rings_note_group_build(&group,64u,10u,RIC_RINGS_NOTE_CHORD_SLIDE,
      RIC_RINGS_NOTE_SOURCE_SEQUENCER,42u,100u,expanded,2u));
  CHECK(ric_rings_event_push_sequencer(&tx,&group));
  CHECK(ric_rings_event_transaction_validate(&tx));
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx,&cursor);
  const auto before=allocator;
  const auto cursor_before=cursor;
  TransactionAbiScratch scratch = {};
  size_t count=77u;
  CHECK(!BuildAbiCommandsFromTransaction(tx,&cursor,&allocator,&scratch,&count));
  CHECK(count==77u);
  CHECK(memcmp(&allocator,&before,sizeof(allocator))==0);
  CHECK(memcmp(&cursor,&cursor_before,sizeof(cursor))==0);
}

/* Drive the real producer, rather than constructing slide groups by hand.
 * One owner survives a reordered chord, ratchet, growth, shrink and release. */
static void test_producer_slide_chain_to_public_abi(void) {
  using namespace ric::rings_event;
  ric_rings_seq_event_producer_t producer = {};
  ric_rings_owner_allocator_t ids = {};
  ric_rings_seq_event_producer_init(&producer);
  ric_rings_owner_allocator_init(&ids);
  ric_rings_event_transaction_t tx = {};
  GroupAllocatorState allocator = {};
  CHECK(GroupAllocatorInit(&allocator,4u));
  const uint8_t first[]={60u,64u}, reordered[]={64u,60u},
    expanded[]={64u,67u,71u}, reduced[]={69u}, single[]={72u};
  ric_rings_event_transaction_init(&tx,64u);
  CHECK(ric_rings_seq_event_producer_stage_live(&tx,&producer,&ids,
      RIC_RINGS_SEQ_TRANSITION_NOTE,first,2u,1u,100u));
  const uint16_t owner=producer.owner.owner_id;
  CHECK(ric_rings_seq_event_producer_stage_live(&tx,&producer,&ids,
      RIC_RINGS_SEQ_TRANSITION_SLIDE,reordered,2u,4u,100u));
  CHECK(tx.sequencer.count==1u);
  CHECK(ric_rings_seq_event_producer_stage_live(&tx,&producer,&ids,
      RIC_RINGS_SEQ_TRANSITION_RATCHET,reordered,2u,7u,110u));
  CHECK(ric_rings_seq_event_producer_stage_shared(&tx,&producer,&ids,
      RIC_RINGS_SEQ_TRANSITION_SLIDE,expanded,3u,11u,100u));
  CHECK(ric_rings_seq_event_producer_stage_live(&tx,&producer,&ids,
      RIC_RINGS_SEQ_TRANSITION_SLIDE,reduced,1u,20u,100u));
  CHECK(ric_rings_seq_event_producer_stage_live(&tx,&producer,&ids,
      RIC_RINGS_SEQ_TRANSITION_SLIDE,single,1u,30u,100u));
  CHECK(ric_rings_seq_event_producer_stage_shared(&tx,&producer,&ids,
      RIC_RINGS_SEQ_TRANSITION_RELEASE,0,0u,40u,0u));
  CHECK(ids.last==owner && producer.owner.count==0u);
  CHECK(ric_rings_event_transaction_validate(&tx));
  ric_rings_event_cursor_t cursor = {};
  ric_rings_event_cursor_init(&tx,&cursor);
  TransactionAbiScratch scratch = {};
  size_t count=0u;
  CHECK(BuildAbiCommandsFromTransaction(tx,&cursor,&allocator,&scratch,&count));
  CHECK(count==11u);
  if(count!=11u) return;
  const uint8_t offsets[]={1u,1u,7u,7u,11u,11u,20u,20u,20u,30u,40u};
  for(size_t i=0;i<count;++i) {
    CHECK(scratch.abi[i].owner_id==owner);
    CHECK(scratch.abi[i].sample_offset==offsets[i]);
    CHECK(!scratch.abi[i].reset_before_note_on);
  }
  CHECK(scratch.abi[2].kind==RIC_RINGS_ABI_RETRIGGER &&
        scratch.abi[3].kind==RIC_RINGS_ABI_RETRIGGER);
  CHECK(scratch.abi[4].kind==RIC_RINGS_ABI_PITCH &&
        scratch.abi[5].kind==RIC_RINGS_ABI_NOTE_ON);
  CHECK(scratch.abi[9].kind==RIC_RINGS_ABI_PITCH && scratch.abi[9].note==72u);
  CHECK(scratch.abi[10].kind==RIC_RINGS_ABI_NOTE_OFF && scratch.abi[10].note==72u);
  for(size_t i=0;i<4u;++i) CHECK(!allocator.voices[i].owned);
}

int main(void) {
  test_producer_slide_chain_to_public_abi();
  test_slide_capacity_failure_is_atomic();
  test_mixed_slide_to_public_abi();
  test_pitch_group_to_public_abi();
  test_note_group_to_public_abi();
  test_off_uses_saved_owner_voice_mapping();
  test_rejects_global_strum_without_committing();
  test_allocator_failure_is_atomic();
  test_dsp_tail_confirmation_gates_allocator_reuse();
  if (failures) return 1;
  puts("Rings transaction-to-owner-ABI adapter tests: all passed");
  return 0;
}
