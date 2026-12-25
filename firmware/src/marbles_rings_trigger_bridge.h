/* SPDX-License-Identifier: GPL-3.0-only
 * Marbles -> Rings owner-pair and sample-positioned Strummer transaction bridge.
 * T1/T3 retain separate owner IDs; coincident physical edges coalesce in the
 * transaction strum lane for the combined single-pass Rings Part API.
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
            (MARBLES_TRIGGER_MASK_T1 | MARBLES_TRIGGER_MASK_T3) ||
            (i && plan->events[i].sample_offset ==
                  plan->events[i - 1u].sample_offset))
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
/* Shared pitch conversion for pitch-only and strum paths. No owner allocation. */
static inline uint8_t marbles_rings_pitch_note(
    const marbles_routing_t *routing, uint8_t base_note,
    int16_t x1, int16_t x2, uint8_t pitch_span_semitones)
{
    int32_t pitch_q8 = marbles_routing_pitch_offset_q8(
        routing, x1, x2, pitch_span_semitones);
    int32_t delta = pitch_q8 >= 0 ? (pitch_q8 + 128) / 256
                                  : (pitch_q8 - 128) / 256;
    int32_t note = (int32_t)base_note + delta;
    if (note < 0) note = 0;
    if (note > 127) note = 127;
    return (uint8_t)note;
}

/* Append owner one-shot pairs and the coalesced physical Strummer events.
 * Owner pairs remain separate for coincident T1/T3 edges; the Strummer lane
 * carries one mask-3 event at that shared sample. All capacity, offset,
 * provenance and allocator checks complete before either transaction lane is
 * mutated. */
static inline int marbles_rings_trigger_plan_append_note(
    const marbles_rings_trigger_plan_t *plan,
    ric_rings_owner_allocator_t *allocator,
    uint8_t selected_note, uint8_t velocity,
    ric_rings_event_transaction_t *transaction)
{
    ric_rings_owner_allocator_t next_allocator;
    ric_rings_note_group_t staged[MARBLES_RINGS_TRIGGER_MAX_EVENTS * 2u];
    ric_rings_trigger_event_t staged_strums[RIC_RINGS_STRUM_CAPACITY] = {{0}};
    uint8_t i, notes[1], strum_count = 0u;
    uint32_t needed;
    if (!plan || !allocator || !transaction ||
        !plan->block_samples || !velocity || velocity > 127u ||
        plan->event_count > MARBLES_RINGS_TRIGGER_MAX_EVENTS ||
        plan->block_samples != transaction->midi.block_samples ||
        plan->block_samples > 65535u || selected_note > 127u ||
        transaction->failed_closed ||
        !ric_rings_event_transaction_validate(transaction))
        return 0;

    needed = (uint32_t)plan->event_count * 2u;
    if (transaction->sequencer.count > RIC_RINGS_SEQ_GROUP_CAPACITY ||
        needed > RIC_RINGS_SEQ_GROUP_CAPACITY - transaction->sequencer.count ||
        transaction->strum.count > RIC_RINGS_STRUM_CAPACITY ||
        transaction->strum.overflow)
        return 0;

    /* Stage the existing Strummer lane first; merge only disjoint T1/T3 bits
     * at a common sample. This also prevents a second producer from creating
     * duplicate Part offsets or duplicate provenance bits. */
    for (i = 0u; i < transaction->strum.count; ++i) {
        const ric_rings_trigger_event_t *event = &transaction->strum.events[i];
        uint8_t at;
        if (event->sample_offset >= plan->block_samples ||
            event->reserved != 0u || !event->trigger_mask ||
            (event->trigger_mask & (uint8_t)~(RIC_RINGS_STRUM_T1 |
                                               RIC_RINGS_STRUM_T3)))
            return 0;
        at = strum_count;
        while (at && staged_strums[at - 1u].sample_offset > event->sample_offset) {
            staged_strums[at] = staged_strums[at - 1u];
            --at;
        }
        if (at && staged_strums[at - 1u].sample_offset == event->sample_offset) {
            if (staged_strums[at - 1u].trigger_mask & event->trigger_mask)
                return 0;
            staged_strums[at - 1u].trigger_mask |= event->trigger_mask;
        } else if (at < strum_count &&
                   staged_strums[at].sample_offset == event->sample_offset) {
            if (staged_strums[at].trigger_mask & event->trigger_mask)
                return 0;
            staged_strums[at].trigger_mask |= event->trigger_mask;
        } else {
            if (strum_count >= RIC_RINGS_STRUM_CAPACITY) return 0;
            for (uint8_t j = strum_count; j > at; --j)
                staged_strums[j] = staged_strums[j - 1u];
            staged_strums[at] = *event;
            ++strum_count;
        }
    }

    next_allocator = *allocator;
    notes[0] = selected_note;

    /* Preserve separate logical owners for T1 and T3, even when coincident. */
    for (i = 0u; i < plan->event_count; ++i) {
        const marbles_strum_event_t *event = &plan->events[i];
        uint8_t trigger = 0u, at;
        uint16_t owner_id;
        if ((event->source_mask != MARBLES_TRIGGER_MASK_T1 &&
             event->source_mask != MARBLES_TRIGGER_MASK_T3) ||
            event->sample_offset >= plan->block_samples ||
            (i && event->sample_offset < plan->events[i - 1u].sample_offset))
            return 0;
        if (i && event->sample_offset == plan->events[i - 1u].sample_offset &&
            event->source_mask == plan->events[i - 1u].source_mask)
            return 0;
        if (event->source_mask == MARBLES_TRIGGER_MASK_T1)
            trigger = RIC_RINGS_STRUM_T1;
        else
            trigger = RIC_RINGS_STRUM_T3;

        at = strum_count;
        while (at && staged_strums[at - 1u].sample_offset > event->sample_offset) {
            staged_strums[at] = staged_strums[at - 1u];
            --at;
        }
        if (at && staged_strums[at - 1u].sample_offset == event->sample_offset) {
            if (staged_strums[at - 1u].trigger_mask & trigger)
                return 0;
            staged_strums[at - 1u].trigger_mask |= trigger;
        } else if (at < strum_count &&
                   staged_strums[at].sample_offset == event->sample_offset) {
            if (staged_strums[at].trigger_mask & trigger)
                return 0;
            staged_strums[at].trigger_mask |= trigger;
        } else {
            if (strum_count >= RIC_RINGS_STRUM_CAPACITY) return 0;
            for (uint8_t j = strum_count; j > at; --j)
                staged_strums[j] = staged_strums[j - 1u];
            staged_strums[at].sample_offset = (uint16_t)event->sample_offset;
            staged_strums[at].trigger_mask = trigger;
            staged_strums[at].reserved = 0u;
            ++strum_count;
        }

        owner_id = ric_rings_owner_allocator_next(&next_allocator);
        if (!owner_id ||
            !ric_rings_note_group_build(&staged[2u * i], plan->block_samples,
                event->sample_offset, RIC_RINGS_NOTE_ON,
                RIC_RINGS_NOTE_SOURCE_SEQUENCER, owner_id, velocity,
                notes, 1u) ||
            !ric_rings_note_group_build(&staged[2u * i + 1u], plan->block_samples,
                event->sample_offset, RIC_RINGS_NOTE_OFF,
                RIC_RINGS_NOTE_SOURCE_SEQUENCER, owner_id, 0u,
                notes, 1u))
            return 0;
    }

    /* Preflight above makes these bounded writes deterministic. */
    for (i = 0u; i < (uint8_t)needed; ++i) {
        if (!ric_rings_event_push_sequencer(transaction, &staged[i])) {
            ric_rings_event_transaction_fail_closed(transaction);
            return 0;
        }
    }
    for (i = 0u; i < strum_count; ++i)
        transaction->strum.events[i] = staged_strums[i];
    transaction->strum.count = strum_count;
    transaction->validated = 0u;
    if (!ric_rings_event_transaction_validate(transaction)) {
        ric_rings_event_transaction_fail_closed(transaction);
        (void)ric_rings_event_transaction_validate(transaction);
        return 0;
    }
    *allocator = next_allocator;
    return 1;
}
/* Compatibility path: compute Marbles pitch before staging strums. */
static inline int marbles_rings_trigger_plan_append(
    const marbles_rings_trigger_plan_t *plan,
    const marbles_routing_t *routing,
    ric_rings_owner_allocator_t *allocator,
    uint8_t base_note, int16_t x1, int16_t x2,
    uint8_t pitch_span_semitones, uint8_t velocity,
    ric_rings_event_transaction_t *transaction)
{
    if (!routing || base_note > 127u) return 0;
    return marbles_rings_trigger_plan_append_note(plan, allocator,
        marbles_rings_pitch_note(routing, base_note, x1, x2, pitch_span_semitones),
        velocity, transaction);
}
#endif
