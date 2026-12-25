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

/* Shared-allocator form lets the standard sequencer and Marbles consume
 * one monotonic sequencer-source identity namespace while retaining separate
 * per-producer owner snapshots. The shared allocator is committed only after
 * the complete owner transition has been staged successfully. */
static inline int ric_rings_seq_event_producer_stage_shared(
    ric_rings_event_transaction_t *tx,
    ric_rings_seq_event_producer_t *producer,
    ric_rings_owner_allocator_t *shared_allocator,
    uint8_t transition, const uint8_t *notes, uint32_t note_count,
    uint32_t sample_offset, uint8_t velocity)
{
    ric_rings_owner_allocator_t next_allocator;
    uint16_t owner_id = 0u;
    if (!tx || !producer || !shared_allocator) return 0;
    next_allocator = *shared_allocator;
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
    *shared_allocator = next_allocator;
    return 1;
}

/* Retune the current singleton sequencer owner without acquiring an ID,
 * retriggering, or altering gate lifetime. An ownerless pitch update latches
 * in the caller only; a polyphonic owner is ambiguous and rejected.
 * The caller supplies chronologically merged pitch before coincident strum. */
static inline int ric_rings_seq_event_producer_stage_pitch(
    ric_rings_event_transaction_t *tx,
    ric_rings_seq_event_producer_t *producer,
    uint8_t note, uint32_t sample_offset)
{
    ric_rings_note_group_t group;
    if (!tx || !producer || tx->failed_closed || tx->sequencer.overflow ||
        !tx->sequencer.block_samples || sample_offset >= tx->sequencer.block_samples ||
        note > 127u || producer->owner.count > 1u ||
        ((producer->owner.count == 0u) != (producer->owner.owner_id == 0u)) ||
        !ric_rings_seq_owner_notes_valid(producer->owner.notes, producer->owner.count))
        return 0;
    if (!producer->owner.count || producer->owner.notes[0] == note) return 1;
    if (!ric_rings_note_group_build(&group, tx->sequencer.block_samples,
            sample_offset, RIC_RINGS_NOTE_PITCH, RIC_RINGS_NOTE_SOURCE_SEQUENCER,
            producer->owner.owner_id, 0u, &note, 1u)) return 0;
    if (!ric_rings_event_push_sequencer(tx, &group)) {
        ric_rings_event_transaction_fail_closed(tx);
        return 0;
    }
    producer->owner.notes[0] = note;
    return 1;
}

/* Production slide policy: preserve singleton pitch and unchanged chords;
 * changed polyphonic groups retain the existing owner. */
static inline int ric_rings_seq_event_producer_stage_live(
    ric_rings_event_transaction_t *tx, ric_rings_seq_event_producer_t *producer,
    ric_rings_owner_allocator_t *allocator, uint8_t transition,
    const uint8_t *notes, uint32_t count, uint32_t offset, uint8_t velocity)
{
    uint32_t i, j;
    if (!tx || !producer || !allocator || tx->failed_closed ||
        tx->sequencer.overflow || offset >= tx->sequencer.block_samples)
        return 0;
    if (transition == RIC_RINGS_SEQ_TRANSITION_SLIDE) {
        const ric_rings_seq_owner_state_t *owner = &producer->owner;
        if (!count || !ric_rings_seq_owner_notes_valid(notes,count) ||
            !ric_rings_seq_owner_notes_valid(owner->notes,owner->count) ||
            ((owner->count == 0u) != (owner->owner_id == 0u))) return 0;
        if (owner->count == 1u && count == 1u)
            return ric_rings_seq_event_producer_stage_pitch(tx,producer,notes[0],offset);
        if (owner->count == count) {
            for (i=0u;i<count;++i) {
                for (j=0u;j<owner->count && notes[i]!=owner->notes[j];++j) {}
                if (j==owner->count) break;
            }
            if (i==count) return 1;
        }
        if (owner->count) {
            ric_rings_note_group_t group;
            if (!ric_rings_note_group_build(&group,tx->sequencer.block_samples,
                offset,RIC_RINGS_NOTE_CHORD_SLIDE,RIC_RINGS_NOTE_SOURCE_SEQUENCER,
                owner->owner_id,velocity,notes,count)) return 0;
            if (!ric_rings_event_push_sequencer(tx,&group)) {
                ric_rings_event_transaction_fail_closed(tx);
                return 0;
            }
            for (i=0u;i<count;++i) producer->owner.notes[i]=notes[i];
            producer->owner.count=(uint8_t)count;
            return 1;
        }
        transition=RIC_RINGS_SEQ_TRANSITION_NOTE;
    }
    return ric_rings_seq_event_producer_stage_shared(tx,producer,allocator,
        transition,notes,count,offset,velocity);
}

/* Standalone compatibility wrapper for isolated producers and host tests. */
static inline int ric_rings_seq_event_producer_stage(
    ric_rings_event_transaction_t *tx,
    ric_rings_seq_event_producer_t *producer,
    uint8_t transition, const uint8_t *notes, uint32_t note_count,
    uint32_t sample_offset, uint8_t velocity)
{
    return producer && ric_rings_seq_event_producer_stage_shared(
        tx, producer, &producer->allocator, transition, notes, note_count,
        sample_offset, velocity);
}

#endif
