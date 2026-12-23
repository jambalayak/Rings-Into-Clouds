/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "rings_event_abi_adapter.h"
#include "rings_note_group_source.h"

static int failures;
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
  for (size_t i = 0u; i < 4u * sizeof(scratch.abi[0]); ++i)
    CHECK(reinterpret_cast<const uint8_t*>(commands)[i] == 0x5au);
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

int main(void) {
  test_note_group_to_public_abi();
  test_off_uses_saved_owner_voice_mapping();
  test_rejects_global_strum_without_committing();
  test_allocator_failure_is_atomic();
  if (failures) return 1;
  puts("Rings transaction-to-owner-ABI adapter tests: all passed");
  return 0;
}
