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
    ric_rings_note_group_t staged[RIC_RINGS_SEQ_OWNER_MAX_OPS];
    uint32_t i, count, at;
    if (!tx || !plan || plan->count > RIC_RINGS_SEQ_OWNER_MAX_OPS ||
        !tx->sequencer.block_samples ||
        sample_offset >= tx->sequencer.block_samples ||
        tx->sequencer.overflow ||
        tx->sequencer.count > RIC_RINGS_SEQ_GROUP_CAPACITY ||
        plan->count > RIC_RINGS_SEQ_GROUP_CAPACITY - tx->sequencer.count)
        return 0;

    /* Prepare every group before touching the live lane. A bounded local
     * plan is much smaller than copying the complete 45-entry lane on the
     * audio stack, and makes the commit phase failure-free. */
    for (i = 0u; i < plan->count; ++i) {
        const ric_rings_seq_owner_op_t *op = &plan->ops[i];
        uint8_t kind;
        uint8_t note;
        if (!op->owner_id || op->note > 127u ||
            (op->kind != RIC_RINGS_SEQ_OWNER_OFF &&
             op->kind != RIC_RINGS_SEQ_OWNER_ON &&
             op->kind != RIC_RINGS_SEQ_OWNER_RETRIGGER))
            return 0;
        kind = op->kind == RIC_RINGS_SEQ_OWNER_OFF
            ? RIC_RINGS_NOTE_OFF
            : op->kind == RIC_RINGS_SEQ_OWNER_RETRIGGER
                ? RIC_RINGS_NOTE_RETRIGGER : RIC_RINGS_NOTE_ON;
        note = op->note;
        if (!ric_rings_note_group_build_sequencer(&staged[i],
                tx->sequencer.block_samples, sample_offset, kind,
                op->owner_id, kind == RIC_RINGS_NOTE_OFF ? 0u : velocity,
                &note, 1u))
            return 0;
    }

    count = tx->sequencer.count;
    for (i = 0u; i < plan->count; ++i) {
        at = count;
        while (at && tx->sequencer.groups[at - 1u].sample_offset >
                     staged[i].sample_offset) {
            tx->sequencer.groups[at] = tx->sequencer.groups[at - 1u];
            --at;
        }
        tx->sequencer.groups[at] = staged[i];
        ++count;
    }
    tx->sequencer.count = (uint8_t)count;
    if (plan->count)
        tx->validated = 0u;
    return 1;
}

#endif
