/* SPDX-License-Identifier: GPL-3.0-only
 * Sequencer owner-transition plan to Rings event-transaction adapter.
 */
#ifndef RIC_RINGS_SEQ_OWNER_TRANSACTION_H
#define RIC_RINGS_SEQ_OWNER_TRANSACTION_H

#include <stdint.h>
#include "rings_event_transaction.h"
#include "rings_note_group_source.h"
#include "rings_seq_owner_transition.h"

/* A contiguous run with the same operation kind and owner is one atomic
 * chord transition. Preserve run order: slide ON then OFF; ordinary change
 * OFF then ON. Validate every run before touching the transaction. */
static inline int ric_rings_seq_owner_stage_plan(
    ric_rings_event_transaction_t *tx, uint32_t sample_offset,
    const ric_rings_seq_owner_plan_t *plan, uint8_t velocity)
{
    uint32_t i;
    if (!tx || !plan || plan->count > RIC_RINGS_SEQ_OWNER_MAX_OPS ||
        !tx->sequencer.block_samples ||
        sample_offset >= tx->sequencer.block_samples)
        return 0;

    /* Validate operation domains and each complete chord run first. */
    i = 0u;
    while (i < plan->count) {
        const ric_rings_seq_owner_op_t *first = &plan->ops[i];
        uint8_t notes[RIC_RINGS_NOTE_GROUP_MAX_NOTES];
        uint8_t kind;
        uint32_t end = i, count, j;
        if (!first->owner_id || first->note > 127u ||
            (first->kind != RIC_RINGS_SEQ_OWNER_OFF &&
             first->kind != RIC_RINGS_SEQ_OWNER_ON &&
             first->kind != RIC_RINGS_SEQ_OWNER_RETRIGGER))
            return 0;
        while (end < plan->count &&
               plan->ops[end].kind == first->kind &&
               plan->ops[end].owner_id == first->owner_id)
            ++end;
        count = end - i;
        if (!count || count > RIC_RINGS_NOTE_GROUP_MAX_NOTES)
            return 0;
        for (j = 0u; j < count; ++j) {
            const ric_rings_seq_owner_op_t *op = &plan->ops[i + j];
            if (!op->owner_id || op->note > 127u ||
                (op->kind != RIC_RINGS_SEQ_OWNER_OFF &&
                 op->kind != RIC_RINGS_SEQ_OWNER_ON &&
                 op->kind != RIC_RINGS_SEQ_OWNER_RETRIGGER))
                return 0;
            notes[j] = op->note;
        }
        kind = first->kind == RIC_RINGS_SEQ_OWNER_OFF
            ? RIC_RINGS_NOTE_OFF
            : first->kind == RIC_RINGS_SEQ_OWNER_RETRIGGER
                ? RIC_RINGS_NOTE_RETRIGGER : RIC_RINGS_NOTE_ON;
        {
            ric_rings_note_group_t check;
            if (!ric_rings_note_group_build(&check,
                    tx->sequencer.block_samples, sample_offset, kind,
                    RIC_RINGS_NOTE_SOURCE_SEQUENCER, first->owner_id,
                    kind == RIC_RINGS_NOTE_OFF ? 0u : velocity,
                    notes, count))
                return 0;
        }
        i = end;
    }

    /* Stage one complete note group for each validated contiguous run. */
    i = 0u;
    while (i < plan->count) {
        const ric_rings_seq_owner_op_t *first = &plan->ops[i];
        uint8_t notes[RIC_RINGS_NOTE_GROUP_MAX_NOTES];
        uint8_t kind = first->kind == RIC_RINGS_SEQ_OWNER_OFF
            ? RIC_RINGS_NOTE_OFF
            : first->kind == RIC_RINGS_SEQ_OWNER_RETRIGGER
                ? RIC_RINGS_NOTE_RETRIGGER : RIC_RINGS_NOTE_ON;
        uint32_t end = i, j, count;
        ric_rings_note_group_t group;
        while (end < plan->count &&
               plan->ops[end].kind == first->kind &&
               plan->ops[end].owner_id == first->owner_id)
            ++end;
        count = end - i;
        for (j = 0u; j < count; ++j)
            notes[j] = plan->ops[i + j].note;
        if (!ric_rings_note_group_build(&group,
                tx->sequencer.block_samples, sample_offset, kind,
                RIC_RINGS_NOTE_SOURCE_SEQUENCER, first->owner_id,
                kind == RIC_RINGS_NOTE_OFF ? 0u : velocity,
                notes, count) ||
            !ric_rings_event_push_sequencer(tx, &group))
            return 0;
        i = end;
    }
    return 1;
}

#endif
