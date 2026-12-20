/* SPDX-License-Identifier: GPL-3.0-only
 * Sequencer owner-transition plan to Rings event-transaction adapter.
 */
#ifndef RIC_RINGS_SEQ_OWNER_TRANSACTION_H
#define RIC_RINGS_SEQ_OWNER_TRANSACTION_H

#include <stdint.h>
#include "rings_event_transaction.h"
#include "rings_note_group_source.h"
#include "rings_seq_owner_transition.h"

/* Validate the complete plan before mutating the transaction. Each operation
 * becomes a one-note group; stable insertion preserves operation order when
 * several operations share one sample offset. */
static inline int ric_rings_seq_owner_stage_plan(
    ric_rings_event_transaction_t *tx, uint32_t sample_offset,
    const ric_rings_seq_owner_plan_t *plan, uint8_t velocity)
{
    uint32_t i;
    if (!tx || !plan || plan->count > RIC_RINGS_SEQ_OWNER_MAX_OPS ||
        !tx->sequencer.block_samples ||
        sample_offset >= tx->sequencer.block_samples ||
        tx->sequencer.overflow ||
        tx->sequencer.count > RIC_RINGS_SEQ_GROUP_CAPACITY ||
        plan->count > RIC_RINGS_SEQ_GROUP_CAPACITY - tx->sequencer.count)
        return 0;
    for (i = 0u; i < plan->count; ++i) {
        const ric_rings_seq_owner_op_t *op = &plan->ops[i];
        if (!op->owner_id || op->note > 127u ||
            (op->kind != RIC_RINGS_SEQ_OWNER_OFF &&
             op->kind != RIC_RINGS_SEQ_OWNER_ON &&
             op->kind != RIC_RINGS_SEQ_OWNER_RETRIGGER))
            return 0;
    }
    for (i = 0u; i < plan->count; ++i) {
        const ric_rings_seq_owner_op_t *op = &plan->ops[i];
        ric_rings_note_group_t group;
        uint8_t kind = op->kind == RIC_RINGS_SEQ_OWNER_OFF
            ? RIC_RINGS_NOTE_OFF
            : op->kind == RIC_RINGS_SEQ_OWNER_RETRIGGER
                ? RIC_RINGS_NOTE_RETRIGGER : RIC_RINGS_NOTE_ON;
        uint8_t note = op->note;
        if (!ric_rings_note_group_build(&group, tx->sequencer.block_samples,
                sample_offset, kind, RIC_RINGS_NOTE_SOURCE_SEQUENCER,
                op->owner_id, kind == RIC_RINGS_NOTE_OFF ? 0u : velocity,
                &note, 1u) ||
            !ric_rings_event_push_sequencer(tx, &group))
            return 0;
    }
    return 1;
}

#endif
