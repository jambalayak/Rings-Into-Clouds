/* SPDX-License-Identifier: GPL-3.0-only
 * Isolated Marbles -> Rings trigger event planner.
 *
 * This preserves trigger offsets and T1/T3 identity for a future offset-aware
 * Rings Part API. It does not call Strummer or Rings and is not audio routing.
 */
#ifndef RIC_MARBLES_RINGS_TRIGGER_BRIDGE_H
#define RIC_MARBLES_RINGS_TRIGGER_BRIDGE_H
#include <stdint.h>
#include "marbles_routing.h"
#include "rings_note_group_source.h"
#include "rings_event_transaction.h"

#define MARBLES_RINGS_TRIGGER_MAX_EVENTS 2u

enum {
    MARBLES_RINGS_TRIGGER_BLOCK_BOOLEAN_COMPATIBLE = 1u << 0,
    MARBLES_RINGS_TRIGGER_NEEDS_OFFSET_AWARE_PART = 1u << 1,
    MARBLES_RINGS_TRIGGER_HAS_MULTIPLE_SOURCES = 1u << 2
};

typedef struct {
    marbles_strum_event_t events[MARBLES_RINGS_TRIGGER_MAX_EVENTS];
    uint8_t event_count;
    uint8_t flags;
    uint32_t block_samples;
} marbles_rings_trigger_plan_t;

/* Build a sorted, bounded plan for the current audio block.
 * Returns 1 for a valid plan (including an empty plan), 0 for invalid input.
 * A single event at offset zero can be represented by today's block boolean.
 * Any non-zero offset or multiple source/event identity requires a future
 * offset-aware Part API. T2 is deliberately not accepted here: it is the master clock. */
static inline int marbles_rings_trigger_plan_build(
    const marbles_routing_t *routing,
    uint8_t t1, uint32_t t1_offset,
    uint8_t t3, uint32_t t3_offset,
    uint32_t block_samples,
    marbles_rings_trigger_plan_t *plan)
{
    uint8_t i;
    if (!routing || !plan || !block_samples)
        return 0;
    plan->event_count = 0u;
    plan->flags = 0u;
    plan->block_samples = block_samples;
    if (t1 && routing->trigger_destination[0] == MARBLES_ROUTE_STRUM &&
        t1_offset >= block_samples)
        return 0;
    if (t3 && routing->trigger_destination[1] == MARBLES_ROUTE_STRUM &&
        t3_offset >= block_samples)
        return 0;

    plan->event_count = marbles_routing_collect_strums(
        routing, t1, t1_offset, t3, t3_offset, block_samples,
        plan->events, MARBLES_RINGS_TRIGGER_MAX_EVENTS);

    for (i = 0u; i < plan->event_count; ++i) {
        if (plan->events[i].source_mask ==
            (MARBLES_TRIGGER_MASK_T1 | MARBLES_TRIGGER_MASK_T3))
            plan->flags |= MARBLES_RINGS_TRIGGER_HAS_MULTIPLE_SOURCES;
    }

    if (plan->event_count == 1u &&
        plan->events[0].sample_offset == 0u &&
        !(plan->flags & MARBLES_RINGS_TRIGGER_HAS_MULTIPLE_SOURCES)) {
        plan->flags |= MARBLES_RINGS_TRIGGER_BLOCK_BOOLEAN_COMPATIBLE;
    } else if (plan->event_count) {
        plan->flags |= MARBLES_RINGS_TRIGGER_NEEDS_OFFSET_AWARE_PART;
    }
    if (plan->event_count > 1u ||
        (plan->flags & MARBLES_RINGS_TRIGGER_HAS_MULTIPLE_SOURCES))
        plan->flags |= MARBLES_RINGS_TRIGGER_NEEDS_OFFSET_AWARE_PART;
    return 1;
}
/* Atomically append a complete Marbles trigger plan to the Rings transaction.
 * The transaction is copied first, so a bad plan or full strum lane cannot
 * expose a partial set of triggers to the downstream renderer. */
static inline int marbles_rings_trigger_plan_append(
    const marbles_rings_trigger_plan_t *plan,
    const marbles_routing_t *routing,
    ric_rings_owner_allocator_t *allocator,
    uint8_t base_note, int16_t x1, int16_t x2,
    uint8_t pitch_span_semitones, uint8_t velocity,
    ric_rings_event_transaction_t *transaction)
{
    ric_rings_event_transaction_t pending;
    ric_rings_owner_allocator_t next_allocator;
    uint8_t i, notes[1];
    int32_t pitch_q8, semitone_delta, note;
    if (!plan || !routing || !allocator || !transaction ||
        !plan->block_samples || !velocity || velocity > 127u ||
        plan->event_count > MARBLES_RINGS_TRIGGER_MAX_EVENTS ||
        plan->block_samples != transaction->midi.block_samples ||
        base_note > 127u)
        return 0;
    pending = *transaction;
    next_allocator = *allocator;
    if (!ric_rings_event_transaction_validate(&pending))
        return 0;
    pitch_q8 = marbles_routing_pitch_offset_q8(
        routing, x1, x2, pitch_span_semitones);
    semitone_delta = pitch_q8 >= 0
        ? ((int32_t)pitch_q8 + 128) / 256
        : ((int32_t)pitch_q8 - 128) / 256;
    note = (int32_t)base_note + semitone_delta;
    if (note < 0) note = 0;
    if (note > 127) note = 127;
    notes[0] = (uint8_t)note;
    for (i = 0u; i < plan->event_count; ++i) {
        const marbles_strum_event_t *event = &plan->events[i];
        uint16_t owner_id;
        ric_rings_note_group_t on, off;
        if (event->source_mask != MARBLES_TRIGGER_MASK_T1 &&
            event->source_mask != MARBLES_TRIGGER_MASK_T3)
            return 0;
        owner_id = ric_rings_owner_allocator_next(&next_allocator);
        if (!owner_id ||
            !ric_rings_note_group_build(&on, plan->block_samples,
                event->sample_offset, RIC_RINGS_NOTE_ON,
                RIC_RINGS_NOTE_SOURCE_SEQUENCER, owner_id, velocity,
                notes, 1u) ||
            !ric_rings_note_group_build(&off, plan->block_samples,
                event->sample_offset, RIC_RINGS_NOTE_OFF,
                RIC_RINGS_NOTE_SOURCE_SEQUENCER, owner_id, 0u,
                notes, 1u) ||
            !ric_rings_event_push_sequencer(&pending, &on) ||
            !ric_rings_event_push_sequencer(&pending, &off))
            return 0;
    }
    if (!ric_rings_event_transaction_validate(&pending))
        return 0;
    *transaction = pending;
    *allocator = next_allocator;
    return 1;
}
#endif
