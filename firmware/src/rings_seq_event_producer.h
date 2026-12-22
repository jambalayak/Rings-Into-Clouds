/* SPDX-License-Identifier: GPL-3.0-only
 * Stateful standard-sequencer producer for source-owned Rings note groups.
 */
#ifndef RIC_RINGS_SEQ_EVENT_PRODUCER_H
#define RIC_RINGS_SEQ_EVENT_PRODUCER_H

#include <stdint.h>
#include "rings_seq_owner_transaction.h"
#include "rings_note_owner_ids.h"

typedef struct {
    ric_rings_seq_owner_state_t owner;
    ric_rings_owner_allocator_t allocator;
} ric_rings_seq_event_producer_t;

static inline void ric_rings_seq_event_producer_init(
    ric_rings_seq_event_producer_t *producer)
{
    if (!producer) return;
    ric_rings_seq_owner_state_init(&producer->owner);
    ric_rings_owner_allocator_init(&producer->allocator);
}

/* Allocate a fresh identity only for a new NOTE transition. SLIDE and
 * RETRIGGER retain the current owner; TIE and RELEASE never allocate.
 * The allocator and owner snapshot are both unchanged if staging fails. */
static inline int ric_rings_seq_event_producer_stage(
    ric_rings_event_transaction_t *tx,
    ric_rings_seq_event_producer_t *producer,
    uint8_t transition, const uint8_t *notes, uint32_t note_count,
    uint32_t sample_offset, uint8_t velocity)
{
    ric_rings_owner_allocator_t next_allocator;
    uint16_t owner_id = 0u;
    if (!tx || !producer) return 0;
    next_allocator = producer->allocator;
    if (transition == RIC_RINGS_SEQ_TRANSITION_NOTE) {
        owner_id = ric_rings_owner_allocator_next(&next_allocator);
        if (!owner_id) return 0;
    } else if (transition == RIC_RINGS_SEQ_TRANSITION_SLIDE ||
               transition == RIC_RINGS_SEQ_TRANSITION_RATCHET) {
        owner_id = producer->owner.owner_id;
        if (!owner_id) return 0;
    } else if (transition != RIC_RINGS_SEQ_TRANSITION_TIE &&
               transition != RIC_RINGS_SEQ_TRANSITION_RELEASE) {
        return 0;
    }
    if (!ric_rings_seq_owner_transition_stage(tx, &producer->owner,
            transition, owner_id, notes, note_count, sample_offset, velocity))
        return 0;
    producer->allocator = next_allocator;
    return 1;
}

#endif
