/* SPDX-License-Identifier: GPL-3.0-only
 * Stateful ARP producer for complete Rings chord-owner groups.
 */
#ifndef RIC_RINGS_ARP_EVENT_PRODUCER_H
#define RIC_RINGS_ARP_EVENT_PRODUCER_H

#include <stdint.h>
#include "rings_arp_owner_transaction.h"
#include "rings_note_owner_ids.h"

typedef struct {
    ric_rings_owner_allocator_t allocator;
    uint16_t owner_id;
    uint8_t note_count;
    uint8_t notes[RIC_RINGS_NOTE_GROUP_MAX_NOTES];
} ric_rings_arp_event_producer_t;

static inline void ric_rings_arp_event_producer_init(
    ric_rings_arp_event_producer_t *producer)
{
    if (!producer) return;
    ric_rings_owner_allocator_init(&producer->allocator);
    producer->owner_id = 0u;
    producer->note_count = 0u;
}

/* A new ARP step closes the previous saved chord and starts a new owner.
 * RETRIGGER keeps the same owner and exact chord snapshot. OFF always uses
 * the stored notes, never a chord rebuilt from current held keys. */
static inline int ric_rings_arp_event_producer_on(
    ric_rings_event_transaction_t *tx,
    ric_rings_arp_event_producer_t *producer,
    uint32_t sample_offset, const uint8_t *notes, uint32_t note_count,
    uint8_t velocity)
{
    ric_rings_owner_allocator_t next_allocator;
    ric_rings_note_group_t old_group, new_group;
    uint16_t next_owner;
    uint32_t needed;
    if (!tx || !producer || !notes || !note_count ||
        note_count > RIC_RINGS_NOTE_GROUP_MAX_NOTES || !velocity ||
        !tx->arp.block_samples || tx->failed_closed || tx->arp.overflow)
        return 0;
    next_allocator = producer->allocator;
    next_owner = ric_rings_owner_allocator_next(&next_allocator);
    if (!next_owner) return 0;
    if (producer->owner_id) {
        if (!ric_rings_note_group_build(&old_group, tx->arp.block_samples,
                sample_offset, RIC_RINGS_NOTE_OFF,
                RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR, producer->owner_id,
                0u, producer->notes, producer->note_count))
            return 0;
    }
    if (!ric_rings_note_group_build(&new_group, tx->arp.block_samples,
            sample_offset, RIC_RINGS_NOTE_ON,
            RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR, next_owner,
            velocity, notes, note_count))
        return 0;
    needed = producer->owner_id ? 2u : 1u;
    if ((uint32_t)tx->arp.count + needed > RIC_RINGS_ARP_GROUP_CAPACITY) {
        ric_rings_event_transaction_fail_closed(tx);
        return 0;
    }
    if (producer->owner_id &&
        !ric_rings_event_push_arp(tx, &old_group)) {
        ric_rings_event_transaction_fail_closed(tx);
        return 0;
    }
    if (!ric_rings_event_push_arp(tx, &new_group)) {
        ric_rings_event_transaction_fail_closed(tx);
        return 0;
    }
    producer->allocator = next_allocator;
    producer->owner_id = next_owner;
    producer->note_count = (uint8_t)note_count;
    for (uint32_t i = 0u; i < note_count; ++i) producer->notes[i] = notes[i];
    return 1;
}

static inline int ric_rings_arp_event_notes_valid(
    const uint8_t *notes, uint32_t note_count)
{
    if (!notes || !note_count || note_count > RIC_RINGS_NOTE_GROUP_MAX_NOTES)
        return 0;
    for (uint32_t i = 0u; i < note_count; ++i) {
        if (notes[i] > 127u) return 0;
        for (uint32_t j = 0u; j < i; ++j)
            if (notes[i] == notes[j]) return 0;
    }
    return 1;
}

static inline int ric_rings_arp_event_producer_retrigger(
    ric_rings_event_transaction_t *tx,
    const ric_rings_arp_event_producer_t *producer,
    uint32_t sample_offset, const uint8_t *notes, uint32_t note_count,
    uint8_t velocity)
{
    if (!tx || !producer || !producer->owner_id ||
        note_count != producer->note_count ||
        !ric_rings_arp_event_notes_valid(notes, note_count) || !velocity)
        return 0;
    for (uint32_t i = 0u; i < note_count; ++i)
        if (notes[i] != producer->notes[i]) return 0;
    return ric_rings_arp_owner_stage_group(tx, sample_offset,
        RIC_RINGS_NOTE_RETRIGGER, producer->owner_id,
        producer->notes, producer->note_count, velocity);
}

/* Track-wide silence/owner teardown has already killed the ARP voices.
 * Forget only the active owner snapshot; retain allocator monotonicity so a
 * later ARP activation cannot reuse an identity from the same producer life. */
static inline void ric_rings_arp_event_producer_forget(
    ric_rings_arp_event_producer_t *producer)
{
    if (!producer) return;
    producer->owner_id = 0u;
    producer->note_count = 0u;
}

static inline int ric_rings_arp_event_producer_off(
    ric_rings_event_transaction_t *tx,
    ric_rings_arp_event_producer_t *producer, uint32_t sample_offset)
{
    if (!tx || !producer) return 0;
    if (!producer->owner_id) return 1;
    if (!ric_rings_arp_owner_stage_group(tx, sample_offset,
            RIC_RINGS_NOTE_OFF, producer->owner_id,
            producer->notes, producer->note_count, 0u))
        return 0;
    producer->owner_id = 0u;
    producer->note_count = 0u;
    return 1;
}

#endif
