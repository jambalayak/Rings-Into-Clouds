/* SPDX-License-Identifier: GPL-3.0-only
 * Atomic sequencer owner-state + Rings transaction adapter.
 */
#ifndef RIC_RINGS_SEQ_OWNER_DISPATCH_H
#define RIC_RINGS_SEQ_OWNER_DISPATCH_H
#include <stdint.h>
#include "rings_seq_owner_transaction.h"

/* Build and validate against a private state copy first. The sequencer lane is
 * restored if staging fails; persistent owner state is published only after
 * every note operation has entered the transaction. This keeps logical chord
 * ownership and the block's event list in lockstep. */
static inline int ric_rings_seq_owner_dispatch(
    ric_rings_event_transaction_t *tx,
    ric_rings_seq_owner_state_t *state,
    uint8_t transition, uint16_t next_owner,
    const uint8_t *notes, uint32_t note_count,
    uint32_t sample_offset, uint8_t velocity)
{
    ric_rings_seq_owner_state_t next;
    ric_rings_seq_owner_plan_t plan;
    ric_rings_seq_group_lane_t saved_lane;
    uint8_t saved_validated;
    if (!tx || !state) return 0;
    next = *state;
    if (ric_rings_seq_owner_plan(state, transition, next_owner,
            notes, note_count, &plan) != RIC_RINGS_SEQ_OWNER_OK ||
        ric_rings_seq_owner_apply(&next, transition, next_owner,
            notes, note_count, &plan) != RIC_RINGS_SEQ_OWNER_OK)
        return 0;
    saved_lane = tx->sequencer;
    saved_validated = tx->validated;
    if (!ric_rings_seq_owner_stage_plan(tx, sample_offset, &plan, velocity)) {
        tx->sequencer = saved_lane;
        tx->validated = saved_validated;
        return 0;
    }
    *state = next;
    return 1;
}
#endif
