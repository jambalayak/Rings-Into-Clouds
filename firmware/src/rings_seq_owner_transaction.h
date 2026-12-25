/* SPDX-License-Identifier: GPL-3.0-only
 * Sequencer owner-transition plan to Rings event-transaction adapter.
 */
#ifndef RIC_RINGS_SEQ_OWNER_TRANSACTION_H
#define RIC_RINGS_SEQ_OWNER_TRANSACTION_H

#include <stdint.h>
#include "rings_event_transaction.h"
#include "rings_note_group_source.h"
#include "rings_seq_owner_transition.h"

/* Convert each contiguous run of operations for one owner and operation kind
 * into one complete chord group. This is required by the consumer allocator:
 * an owner is allocated/released atomically, never one pitch at a time. */
static inline int ric_rings_seq_owner_stage_plan(
    ric_rings_event_transaction_t *tx, uint32_t sample_offset,
    const ric_rings_seq_owner_plan_t *plan, uint8_t velocity)
{
    /* A canonical transition emits zero/one group, or OFF + fresh ON.
     * Eight lane operations do not imply eight independent groups. */
    ric_rings_note_group_t groups[2];
    uint32_t i, group_count = 0u;
    if (!tx || !plan || plan->count > RIC_RINGS_SEQ_OWNER_MAX_OPS ||
        tx->failed_closed || tx->sequencer.overflow ||
        !tx->sequencer.block_samples ||
        sample_offset >= tx->sequencer.block_samples)
        return 0;

    /* Build and validate every complete group before mutating the transaction. */
    for (i = 0u; i < plan->count;) {
        uint32_t j = i, note_count = 0u;
        uint8_t notes[RIC_RINGS_SEQ_OWNER_MAX_NOTES];
        uint8_t group_kind;
        uint16_t owner_id = plan->ops[i].owner_id;
        uint8_t op_kind = plan->ops[i].kind;
        if (!owner_id || group_count >= 2u) return 0;
        switch (op_kind) {
        case RIC_RINGS_SEQ_OWNER_OFF: group_kind=RIC_RINGS_NOTE_OFF; break;
        case RIC_RINGS_SEQ_OWNER_ON: group_kind=RIC_RINGS_NOTE_ON; break;
        case RIC_RINGS_SEQ_OWNER_RETRIGGER: group_kind=RIC_RINGS_NOTE_RETRIGGER; break;
        case RIC_RINGS_SEQ_OWNER_PITCH: group_kind=RIC_RINGS_NOTE_PITCH; break;
        case RIC_RINGS_SEQ_OWNER_CHORD_SLIDE: group_kind=RIC_RINGS_NOTE_CHORD_SLIDE; break;
        default: return 0;
        }
        while (j < plan->count && plan->ops[j].owner_id == owner_id &&
               plan->ops[j].kind == op_kind) {
            if (note_count >= RIC_RINGS_SEQ_OWNER_MAX_NOTES ||
                plan->ops[j].note > 127u)
                return 0;
            notes[note_count++] = plan->ops[j].note;
            ++j;
        }
        if (!ric_rings_note_group_build(&groups[group_count],
                tx->sequencer.block_samples, sample_offset, group_kind,
                RIC_RINGS_NOTE_SOURCE_SEQUENCER, owner_id,
                (group_kind == RIC_RINGS_NOTE_OFF || group_kind == RIC_RINGS_NOTE_PITCH)
                    ? 0u : velocity,
                notes, note_count))
            return 0;
        ++group_count;
        i = j;
    }

    /* Reject impossible multi-group plans before publishing anything,
     * including the historical same-owner ON + partial OFF slide. */
    if (group_count == 2u &&
        (groups[0].kind != RIC_RINGS_NOTE_OFF ||
         groups[1].kind != RIC_RINGS_NOTE_ON ||
         groups[0].owner_id == groups[1].owner_id))
        return 0;
    if ((uint32_t)tx->sequencer.count + group_count >
        RIC_RINGS_SEQ_GROUP_CAPACITY) {
        ric_rings_event_transaction_fail_closed(tx);
        return 0;
    }
    for (i = 0u; i < group_count; ++i) {
        if (!ric_rings_event_push_sequencer(tx, &groups[i])) {
            ric_rings_event_transaction_fail_closed(tx);
            return 0;
        }
    }
    return 1;
}

/* The state transition is committed only after its complete event plan has
 * been staged. On capacity/validation failure the transaction is release-only
 * and the caller's owner snapshot remains unchanged for the next block. */
static inline int ric_rings_seq_owner_transition_stage(
    ric_rings_event_transaction_t *tx,
    ric_rings_seq_owner_state_t *state, uint8_t transition,
    uint16_t next_owner_id, const uint8_t *notes, uint32_t note_count,
    uint32_t sample_offset, uint8_t velocity)
{
    ric_rings_seq_owner_plan_t plan;
    ric_rings_seq_owner_state_t next_state;
    if (!tx || !state ||
        ric_rings_seq_owner_plan(state, transition, next_owner_id,
            notes, note_count, &plan) != RIC_RINGS_SEQ_OWNER_OK)
        return 0;

    /* Validate and apply against a private snapshot before publishing any
     * events. The live owner state is committed only after staging succeeds. */
    next_state = *state;
    if (ric_rings_seq_owner_apply(&next_state, transition, next_owner_id,
            notes, note_count, &plan) != RIC_RINGS_SEQ_OWNER_OK)
        return 0;
    if (!ric_rings_seq_owner_stage_plan(tx, sample_offset, &plan, velocity))
        return 0;
    *state = next_state;
    return 1;
}

#endif
