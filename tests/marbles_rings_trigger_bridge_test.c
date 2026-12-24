/* SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <stdint.h>
#include "../firmware/src/marbles_rings_trigger_bridge.h"
static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL %d: %s\\n", __LINE__, #x); ++failures; } } while (0)

static void test_t2_is_reserved_for_master_clock(void) {
    marbles_routing_t routing;
    marbles_routing_init(&routing);
    CHECK(marbles_routing_trigger_destination(&routing, MARBLES_TRIGGER_T2) ==
          MARBLES_ROUTE_CLOCK);
    CHECK(!marbles_routing_set_trigger(&routing, MARBLES_TRIGGER_T2,
                                       MARBLES_ROUTE_STRUM));
    CHECK(marbles_routing_trigger_destination(&routing, MARBLES_TRIGGER_T2) ==
          MARBLES_ROUTE_CLOCK);
    CHECK(marbles_routing_trigger_destination(&routing, MARBLES_TRIGGER_T1) ==
          MARBLES_ROUTE_STRUM);
    CHECK(marbles_routing_trigger_destination(&routing, MARBLES_TRIGGER_T3) ==
          MARBLES_ROUTE_STRUM);
}

static void test_single_offset_zero_uses_legacy_boolean(void) {
    marbles_routing_t routing;
    marbles_rings_trigger_plan_t plan;
    marbles_routing_init(&routing);
    CHECK(marbles_rings_trigger_plan_build(&routing, 1, 0, 0, 0, 32, &plan));
    CHECK(plan.event_count == 1u);
    CHECK(plan.events[0].sample_offset == 0u);
    CHECK(plan.events[0].source_mask == MARBLES_TRIGGER_MASK_T1);
    CHECK(plan.flags & MARBLES_RINGS_TRIGGER_BLOCK_BOOLEAN_COMPATIBLE);
    CHECK(!(plan.flags & MARBLES_RINGS_TRIGGER_NEEDS_OFFSET_AWARE_PART));
}

static void test_nonzero_offset_requires_extended_part(void) {
    marbles_routing_t routing;
    marbles_rings_trigger_plan_t plan;
    marbles_routing_init(&routing);
    CHECK(marbles_rings_trigger_plan_build(&routing, 1, 17, 0, 0, 32, &plan));
    CHECK(plan.event_count == 1u);
    CHECK(plan.events[0].sample_offset == 17u);
    CHECK(plan.flags & MARBLES_RINGS_TRIGGER_NEEDS_OFFSET_AWARE_PART);
    CHECK(!(plan.flags & MARBLES_RINGS_TRIGGER_BLOCK_BOOLEAN_COMPATIBLE));
}

static void test_two_events_are_sorted_and_keep_identity(void) {
    marbles_routing_t routing;
    marbles_rings_trigger_plan_t plan;
    marbles_routing_init(&routing);
    CHECK(marbles_rings_trigger_plan_build(&routing, 1, 27, 1, 4, 32, &plan));
    CHECK(plan.event_count == 2u);
    CHECK(plan.events[0].sample_offset == 4u);
    CHECK(plan.events[0].source_mask == MARBLES_TRIGGER_MASK_T3);
    CHECK(plan.events[1].sample_offset == 27u);
    CHECK(plan.events[1].source_mask == MARBLES_TRIGGER_MASK_T1);
    CHECK(plan.flags & MARBLES_RINGS_TRIGGER_NEEDS_OFFSET_AWARE_PART);
}

static void test_simultaneous_sources_are_not_silently_collapsed(void) {
    marbles_routing_t routing;
    marbles_rings_trigger_plan_t plan;
    marbles_routing_init(&routing);
    CHECK(marbles_rings_trigger_plan_build(&routing, 1, 12, 1, 12, 32, &plan));
    CHECK(plan.event_count == 2u);
    CHECK(plan.events[0].sample_offset == 12u);
    CHECK(plan.events[0].source_mask == MARBLES_TRIGGER_MASK_T1);
    CHECK(plan.events[1].sample_offset == 12u);
    CHECK(plan.events[1].source_mask == MARBLES_TRIGGER_MASK_T3);
    CHECK(plan.flags & MARBLES_RINGS_TRIGGER_HAS_MULTIPLE_SOURCES);
    CHECK(plan.flags & MARBLES_RINGS_TRIGGER_NEEDS_OFFSET_AWARE_PART);
    CHECK(!(plan.flags & MARBLES_RINGS_TRIGGER_BLOCK_BOOLEAN_COMPATIBLE));
}

static void test_owner_id_exhaustion_fails_atomically(void) {
    marbles_routing_t routing;
    marbles_rings_trigger_plan_t plan;
    ric_rings_event_transaction_t tx;
    ric_rings_owner_allocator_t allocator;
    marbles_routing_init(&routing);
    ric_rings_owner_allocator_init(&allocator);
    allocator.last = UINT16_MAX;
    ric_rings_event_transaction_init(&tx, 32u);
    CHECK(marbles_rings_trigger_plan_build(&routing, 1u, 7u, 0u, 0u, 32u, &plan));
    CHECK(!marbles_rings_trigger_plan_append(&plan, &routing, &allocator,
        60u, 0, 0, 12u, 100u, &tx));
    CHECK(allocator.last == UINT16_MAX);
    CHECK(tx.sequencer.count == 0u);
    CHECK(ric_rings_event_transaction_validate(&tx));
}

static void test_capacity_preflight_fails_without_partial_append(void) {
    marbles_routing_t routing;
    marbles_rings_trigger_plan_t plan;
    ric_rings_event_transaction_t tx;
    ric_rings_owner_allocator_t allocator;
    ric_rings_note_group_t group;
    uint8_t note = 60u;
    uint8_t i;
    marbles_routing_init(&routing);
    ric_rings_owner_allocator_init(&allocator);
    ric_rings_event_transaction_init(&tx, 32u);
    for (i = 0u; i < 42u; ++i) {
        CHECK(ric_rings_note_group_build(&group, 32u, 1u,
            RIC_RINGS_NOTE_ON, RIC_RINGS_NOTE_SOURCE_SEQUENCER,
            (uint16_t)(100u + i), 90u, &note, 1u));
        CHECK(ric_rings_event_push_sequencer(&tx, &group));
    }
    CHECK(tx.sequencer.count == 42u);
    CHECK(ric_rings_event_transaction_validate(&tx));
    CHECK(marbles_rings_trigger_plan_build(
        &routing, 1u, 12u, 1u, 12u, 32u, &plan));
    CHECK(!marbles_rings_trigger_plan_append(&plan, &routing, &allocator,
        60u, 0, 0, 12u, 100u, &tx));
    CHECK(tx.sequencer.count == 42u);
    CHECK(tx.sequencer.groups[41].owner_id == 141u);
    CHECK(allocator.last == 0u);
    CHECK(ric_rings_event_transaction_validate(&tx));
}

static void test_invalid_offsets_and_disabled_routes(void) {
    marbles_routing_t routing;
    marbles_rings_trigger_plan_t plan;
    marbles_routing_init(&routing);
    CHECK(!marbles_rings_trigger_plan_build(&routing, 1, 32, 0, 0, 32, &plan));
    CHECK(marbles_routing_set_trigger(&routing, MARBLES_TRIGGER_T1, MARBLES_ROUTE_OFF));
    CHECK(marbles_rings_trigger_plan_build(&routing, 1, 99, 0, 0, 32, &plan));
    CHECK(plan.event_count == 0u);
    CHECK(plan.flags == 0u);
    CHECK(!marbles_rings_trigger_plan_build(&routing, 0, 0, 0, 0, 0, &plan));
}

static void test_plan_appends_distinct_owner_pairs(void) {
    marbles_routing_t routing;
    marbles_rings_trigger_plan_t plan;
    ric_rings_event_transaction_t tx;
    ric_rings_owner_allocator_t allocator;
    marbles_routing_init(&routing);
    ric_rings_owner_allocator_init(&allocator);
    ric_rings_event_transaction_init(&tx, 32u);
    CHECK(marbles_rings_trigger_plan_build(&routing, 1u, 12u, 1u, 12u, 32u, &plan));
    CHECK(plan.event_count == 2u);
    CHECK(marbles_rings_trigger_plan_append(&plan, &routing, &allocator,
        60u, 32767, 32767, 12u, 100u, &tx));
    CHECK(tx.sequencer.count == 4u);
    CHECK(tx.sequencer.groups[0].kind == RIC_RINGS_NOTE_ON);
    CHECK(tx.sequencer.groups[1].kind == RIC_RINGS_NOTE_OFF);
    CHECK(tx.sequencer.groups[2].kind == RIC_RINGS_NOTE_ON);
    CHECK(tx.sequencer.groups[3].kind == RIC_RINGS_NOTE_OFF);
    CHECK(tx.sequencer.groups[0].sample_offset == 12u);
    CHECK(tx.sequencer.groups[1].sample_offset == 12u);
    CHECK(tx.sequencer.groups[2].sample_offset == 12u);
    CHECK(tx.sequencer.groups[3].sample_offset == 12u);
    CHECK(tx.sequencer.groups[0].owner_id == tx.sequencer.groups[1].owner_id);
    CHECK(tx.sequencer.groups[2].owner_id == tx.sequencer.groups[3].owner_id);
    CHECK(tx.sequencer.groups[0].owner_id != tx.sequencer.groups[2].owner_id);
    CHECK(tx.sequencer.groups[0].notes[0] == tx.sequencer.groups[2].notes[0]);
    CHECK(tx.sequencer.groups[0].notes[0] == 69u); /* +9 semitones from configured X1/X2 amounts */
    CHECK(tx.strum.count == 1u);
    CHECK(tx.strum.events[0].sample_offset == 12u);
    CHECK(tx.strum.events[0].trigger_mask ==
          (RIC_RINGS_STRUM_T1 | RIC_RINGS_STRUM_T3));
    CHECK(tx.strum.events[0].reserved == 0u);
    CHECK(allocator.last == 2u);
    CHECK(ric_rings_event_transaction_validate(&tx));
}


static void test_distinct_offsets_append_distinct_strum_events(void) {
    marbles_routing_t routing;
    marbles_rings_trigger_plan_t plan;
    ric_rings_event_transaction_t tx;
    ric_rings_owner_allocator_t allocator;
    marbles_routing_init(&routing);
    ric_rings_owner_allocator_init(&allocator);
    ric_rings_event_transaction_init(&tx, 32u);
    CHECK(marbles_rings_trigger_plan_build(&routing, 1u, 23u, 1u, 5u, 32u, &plan));
    CHECK(marbles_rings_trigger_plan_append(&plan, &routing, &allocator,
        60u, 0, 0, 12u, 100u, &tx));
    CHECK(tx.sequencer.count == 4u);
    CHECK(tx.strum.count == 2u);
    CHECK(tx.strum.events[0].sample_offset == 5u);
    CHECK(tx.strum.events[0].trigger_mask == RIC_RINGS_STRUM_T3);
    CHECK(tx.strum.events[1].sample_offset == 23u);
    CHECK(tx.strum.events[1].trigger_mask == RIC_RINGS_STRUM_T1);
    CHECK(ric_rings_event_transaction_validate(&tx));
}

static void test_strum_capacity_failure_is_atomic(void) {
    marbles_routing_t routing;
    marbles_rings_trigger_plan_t plan;
    ric_rings_event_transaction_t tx;
    ric_rings_owner_allocator_t allocator;
    uint8_t i;
    marbles_routing_init(&routing);
    ric_rings_owner_allocator_init(&allocator);
    ric_rings_event_transaction_init(&tx, 32u);
    for (i = 0u; i < RIC_RINGS_STRUM_CAPACITY; ++i)
        CHECK(ric_rings_event_push_strum(&tx, i, RIC_RINGS_STRUM_T1));
    CHECK(ric_rings_event_transaction_validate(&tx));
    CHECK(marbles_rings_trigger_plan_build(&routing, 1u, 12u, 0u, 0u, 32u, &plan));
    CHECK(!marbles_rings_trigger_plan_append(&plan, &routing, &allocator,
        60u, 0, 0, 12u, 100u, &tx));
    CHECK(tx.sequencer.count == 0u);
    CHECK(tx.strum.count == RIC_RINGS_STRUM_CAPACITY);
    CHECK(allocator.last == 0u);
    CHECK(ric_rings_event_transaction_validate(&tx));
}

static void test_preexisting_strum_is_coalesced_with_new_source(void) {
    marbles_routing_t routing;
    marbles_rings_trigger_plan_t plan;
    ric_rings_event_transaction_t tx;
    ric_rings_owner_allocator_t allocator;
    marbles_routing_init(&routing);
    ric_rings_owner_allocator_init(&allocator);
    ric_rings_event_transaction_init(&tx, 32u);
    CHECK(ric_rings_event_push_strum(&tx, 12u, RIC_RINGS_STRUM_T1));
    CHECK(ric_rings_event_transaction_validate(&tx));
    CHECK(marbles_rings_trigger_plan_build(&routing, 0u, 0u, 1u, 12u, 32u, &plan));
    CHECK(marbles_rings_trigger_plan_append(&plan, &routing, &allocator,
        60u, 0, 0, 12u, 100u, &tx));
    CHECK(tx.strum.count == 1u);
    CHECK(tx.strum.events[0].sample_offset == 12u);
    CHECK(tx.strum.events[0].trigger_mask ==
          (RIC_RINGS_STRUM_T1 | RIC_RINGS_STRUM_T3));
    CHECK(ric_rings_event_transaction_validate(&tx));
}

int main(void) {
    test_t2_is_reserved_for_master_clock();
    test_single_offset_zero_uses_legacy_boolean();
    test_nonzero_offset_requires_extended_part();
    test_two_events_are_sorted_and_keep_identity();
    test_simultaneous_sources_are_not_silently_collapsed();
    test_owner_id_exhaustion_fails_atomically();
    test_capacity_preflight_fails_without_partial_append();
    test_invalid_offsets_and_disabled_routes();
    test_plan_appends_distinct_owner_pairs();
    test_distinct_offsets_append_distinct_strum_events();
    test_strum_capacity_failure_is_atomic();
    test_preexisting_strum_is_coalesced_with_new_source();
    if (failures) return 1;
    puts("Marbles-Rings trigger bridge tests: all passed");
    return 0;
}
