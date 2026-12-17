/* SPDX-License-Identifier: GPL-3.0-only
 * Stable ARP chord ownership and transaction staging.
 */
#ifndef RIC_RINGS_ARP_OWNER_STATE_H
#define RIC_RINGS_ARP_OWNER_STATE_H
#include <stdint.h>
#include "rings_arp_owner_transaction.h"
#include "rings_note_owner_ids.h"

static inline int ric_rings_arp_owner_notes_valid(const uint8_t *notes, uint32_t count)
{
    uint32_t i, j;
    if (!notes || !count || count > RIC_RINGS_NOTE_GROUP_MAX_NOTES) return 0;
    for (i = 0u; i < count; ++i) {
        if (notes[i] > 127u) return 0;
        for (j = 0u; j < i; ++j) if (notes[i] == notes[j]) return 0;
    }
    return 1;
}

typedef struct {
    ric_rings_owner_allocator_t allocator;
    uint16_t owner_id;
    uint8_t count;
    uint8_t notes[RIC_RINGS_NOTE_GROUP_MAX_NOTES];
    uint8_t velocity;
} ric_rings_arp_owner_state_t;

static inline void ric_rings_arp_owner_state_init(ric_rings_arp_owner_state_t *state)
{
    if (!state) return;
    ric_rings_owner_allocator_init(&state->allocator);
    state->owner_id = 0u;
    state->count = 0u;
    state->velocity = 0u;
}

/* Close the previous chord and start a new owner at the same sample. State
 * commits only after both groups stage; any push failure poisons the lane. */
static inline int ric_rings_arp_owner_fire(
    ric_rings_arp_owner_state_t *state, ric_rings_event_transaction_t *tx,
    uint32_t sample_offset, const uint8_t *notes, uint32_t note_count,
    uint8_t velocity)
{
    uint16_t next_id;
    uint32_t i;
    if (!state || !tx || !ric_rings_arp_owner_notes_valid(notes,note_count) ||
        !velocity || state->count > RIC_RINGS_NOTE_GROUP_MAX_NOTES ||
        ((state->count == 0u) != (state->owner_id == 0u)))
        return 0;
    next_id = (uint16_t)(state->allocator.last + 1u);
    if (!next_id) next_id = 1u;
    if (state->count && !ric_rings_arp_owner_stage_group(tx,sample_offset,
            RIC_RINGS_NOTE_OFF,state->owner_id,state->notes,state->count,0u))
        return 0;
    if (!ric_rings_arp_owner_stage_group(tx,sample_offset,
            RIC_RINGS_NOTE_ON,next_id,notes,note_count,velocity))
        return 0;
    state->allocator.last = next_id;
    state->owner_id = next_id;
    state->count = (uint8_t)note_count;
    state->velocity = velocity;
    for (i = 0u; i < note_count; ++i) state->notes[i] = notes[i];
    return 1;
}

static inline int ric_rings_arp_owner_retrigger(
    const ric_rings_arp_owner_state_t *state,
    ric_rings_event_transaction_t *tx, uint32_t sample_offset)
{
    return state && state->owner_id && state->count &&
        ric_rings_arp_owner_stage_group(tx,sample_offset,RIC_RINGS_NOTE_RETRIGGER,
            state->owner_id,state->notes,state->count,state->velocity);
}

static inline int ric_rings_arp_owner_release(
    ric_rings_arp_owner_state_t *state, ric_rings_event_transaction_t *tx,
    uint32_t sample_offset)
{
    if (!state || !tx || !state->owner_id || !state->count ||
        !ric_rings_arp_owner_stage_group(tx,sample_offset,RIC_RINGS_NOTE_OFF,
            state->owner_id,state->notes,state->count,0u))
        return 0;
    state->owner_id = 0u;
    state->count = 0u;
    state->velocity = 0u;
    return 1;
}
#endif
