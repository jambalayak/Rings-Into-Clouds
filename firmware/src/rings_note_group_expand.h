/* SPDX-License-Identifier: GPL-3.0-only
 * Atomic expansion of source-owned chord groups into audible note edges.
 */
#ifndef RIC_RINGS_NOTE_GROUP_EXPAND_H
#define RIC_RINGS_NOTE_GROUP_EXPAND_H

#include "rings_note_group_batch.h"
#include "rings_note_ownership.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Expand complete chord groups while preserving overlapping pitch ownership.
 * A pitch is sent ON only for its first owner and OFF only for its last owner.
 * RETRIGGER emits ON only for pitches already owned by this same group owner.
 * Both output and ownership remain unchanged if any input or capacity check
 * fails. The caller still decides when/how to hand the resulting batch to DSP.
 */
static inline int ric_rings_note_group_expand(
    const ric_rings_note_group_batch_t *groups,
    ric_rings_note_ownership_t *ownership,
    ric_rings_note_event_batch_t *output)
{
    ric_rings_note_ownership_t next_ownership;
    ric_rings_note_event_batch_t next_output;
    uint32_t i, j;

    if (!groups || !ownership || !output || groups->overflow ||
        ownership->overflow || output->overflow ||
        !groups->block_samples ||
        groups->block_samples != output->block_samples ||
        groups->count > RIC_RINGS_NOTE_GROUP_CAPACITY ||
        output->count > RIC_RINGS_NOTE_EVENT_CAPACITY)
        return 0;

    next_ownership = *ownership;
    next_output = *output;

    for (i = 0; i < groups->count; ++i) {
        const ric_rings_note_group_t *group = &groups->groups[i];
        if (!ric_rings_note_group_valid(group, groups->block_samples))
            return 0;

        for (j = 0; j < group->note_count; ++j) {
            const uint8_t note = group->notes[j];
            const uint8_t is_on = group->kind != RIC_RINGS_NOTE_OFF;
            const uint8_t result = ric_rings_note_ownership_apply(
                &next_ownership, group->source, group->owner_id,
                is_on ? RIC_RINGS_NOTE_ON : RIC_RINGS_NOTE_OFF,
                note, group->kind == RIC_RINGS_NOTE_RETRIGGER);

            /* RETRIGGER is valid only when this exact source/owner already
             * holds the pitch; it must never create a new note owner. */
            if (group->kind == RIC_RINGS_NOTE_RETRIGGER &&
                result != RIC_RINGS_OWNERSHIP_RETRIGGER)
                return 0;

            ric_rings_note_event_t event;
            uint8_t emit = 0u;
            if (result == RIC_RINGS_OWNERSHIP_NOTE_ON ||
                result == RIC_RINGS_OWNERSHIP_NOTE_OFF) {
                emit = 1u;
            } else if (result == RIC_RINGS_OWNERSHIP_RETRIGGER) {
                emit = 1u;
            } else if (result == RIC_RINGS_OWNERSHIP_HELD ||
                       result == RIC_RINGS_OWNERSHIP_DUPLICATE) {
                emit = 0u;
            } else {
                return 0;
            }

            if (!emit) continue;
            event.sample_offset = group->sample_offset;
            event.kind = is_on ? RIC_RINGS_NOTE_ON : RIC_RINGS_NOTE_OFF;
            event.source = group->source;
            event.note = note;
            event.velocity = is_on ? group->velocity : 0u;
            if (!ric_rings_note_event_batch_push(&next_output, &event))
                return 0;
        }
    }

    *ownership = next_ownership;
    *output = next_output;
    return 1;
}

#ifdef __cplusplus
}
#endif
#endif
