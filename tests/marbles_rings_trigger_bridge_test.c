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
    CHECK(plan.event_count == 1u);
    CHECK(plan.events[0].sample_offset == 12u);
    CHECK(plan.events[0].source_mask ==
        (MARBLES_TRIGGER_MASK_T1 | MARBLES_TRIGGER_MASK_T3));
    CHECK(plan.flags & MARBLES_RINGS_TRIGGER_HAS_MULTIPLE_SOURCES);
    CHECK(plan.flags & MARBLES_RINGS_TRIGGER_NEEDS_OFFSET_AWARE_PART);
    CHECK(!(plan.flags & MARBLES_RINGS_TRIGGER_BLOCK_BOOLEAN_COMPATIBLE));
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

static void test_plan_appends_atomically_to_rings_transaction(void) {
    marbles_routing_t routing;
    marbles_rings_trigger_plan_t plan;
    ric_rings_event_transaction_t tx;
    ric_rings_event_cursor_t cursor;
    ric_rings_event_action_t action = {0};

    marbles_routing_init(&routing);
    ric_rings_event_transaction_init(&tx, 32u);
    CHECK(marbles_rings_trigger_plan_build(&routing, 1u, 12u, 1u, 12u, 32u, &plan));
    CHECK(plan.event_count == 1u);
    CHECK(marbles_rings_trigger_plan_append(&plan, &tx));
    CHECK(tx.strum.count == 1u);
    CHECK(tx.strum.events[0].sample_offset == 12u);
    CHECK(tx.strum.events[0].trigger_mask ==
          (RIC_RINGS_STRUM_T1 | RIC_RINGS_STRUM_T3));
    CHECK(ric_rings_event_transaction_validate(&tx));
    ric_rings_event_cursor_init(&tx, &cursor);
    CHECK(ric_rings_event_transaction_next(&tx, &cursor, &action));
    CHECK(action.kind == RIC_RINGS_ACTION_STRUM);
    CHECK(action.strum.trigger_mask ==
          (RIC_RINGS_STRUM_T1 | RIC_RINGS_STRUM_T3));

    /* A full transaction rejects the entire plan without changing its lane. */
    ric_rings_event_transaction_init(&tx, 32u);
    CHECK(ric_rings_event_push_strum(&tx, 2u, RIC_RINGS_STRUM_T1));
    CHECK(ric_rings_event_push_strum(&tx, 20u, RIC_RINGS_STRUM_T3));
    CHECK(ric_rings_event_transaction_validate(&tx));
    CHECK(!marbles_rings_trigger_plan_append(&plan, &tx));
    CHECK(tx.strum.count == 2u);
    CHECK(!tx.strum.overflow);
    CHECK(tx.strum.events[0].sample_offset == 2u);
    CHECK(tx.strum.events[1].sample_offset == 20u);
}

int main(void) {
    test_t2_is_reserved_for_master_clock();
    test_single_offset_zero_uses_legacy_boolean();
    test_nonzero_offset_requires_extended_part();
    test_two_events_are_sorted_and_keep_identity();
    test_simultaneous_sources_are_not_silently_collapsed();
    test_invalid_offsets_and_disabled_routes();
    test_plan_appends_atomically_to_rings_transaction();
    if (failures) return 1;
    puts("Marbles-Rings trigger bridge tests: all passed");
    return 0;
}
