/* SPDX-License-Identifier: GPL-3.0-only
 * ARP chord-owner to Rings event-transaction adapter.
 */
#ifndef RIC_RINGS_ARP_OWNER_TRANSACTION_H
#define RIC_RINGS_ARP_OWNER_TRANSACTION_H

#include <stdint.h>
#include "rings_event_transaction.h"
#include "rings_note_group_source.h"

/* Stage one complete ARP chord transition. The caller retains owner_id and
 * the exact chord pitch snapshot until its gate ends; OFF must use that saved
 * pitch set, not rebuild from the current held-key list. Validate before the
 * transaction is mutated. */
static inline int ric_rings_arp_owner_stage_group(
    ric_rings_event_transaction_t *tx, uint32_t sample_offset,
    uint8_t kind, uint16_t owner_id, const uint8_t *notes,
    uint32_t note_count, uint8_t velocity)
{
    ric_rings_note_group_t group;
    uint8_t source_velocity;
    if (!tx || !owner_id || !notes ||
        note_count == 0u || note_count > RIC_RINGS_NOTE_GROUP_MAX_NOTES ||
        (kind != RIC_RINGS_NOTE_ON && kind != RIC_RINGS_NOTE_OFF &&
         kind != RIC_RINGS_NOTE_RETRIGGER) ||
        (kind == RIC_RINGS_NOTE_OFF ? velocity != 0u : velocity == 0u))
        return 0;
    source_velocity = kind == RIC_RINGS_NOTE_OFF ? 0u : velocity;
    if (!ric_rings_note_group_build(&group, tx->arp.block_samples,
            sample_offset, kind, RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR,
            owner_id, source_velocity, notes, note_count))
        return 0;
    return ric_rings_event_push_arp(tx, &group);
}

#endif
