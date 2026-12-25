/* SPDX-License-Identifier: GPL-3.0-only
 * Compact block-local chord operations for Rings note staging.
 */
#ifndef RIC_RINGS_NOTE_GROUP_BATCH_H
#define RIC_RINGS_NOTE_GROUP_BATCH_H
#include <stdint.h>
#include "rings_note_event_batch.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RIC_RINGS_NOTE_GROUP_MAX_NOTES 4u
#define RIC_RINGS_NOTE_GROUP_CAPACITY 128u

/* RETRIGGER rearticulates an already-owned pitch without changing ownership.
 * Owner IDs are local to source and stable from ON through OFF/tie chains. */
enum { RIC_RINGS_NOTE_RETRIGGER = 3u };
/* Producer-only encoding; native ABI PITCH is 5, STRUM is 4. */
enum { RIC_RINGS_NOTE_PITCH = 4u, RIC_RINGS_NOTE_CHORD_SLIDE = 5u };

typedef struct {
    uint16_t sample_offset;
    uint16_t owner_id;
    uint8_t kind, source, note_count, velocity;
    uint8_t notes[RIC_RINGS_NOTE_GROUP_MAX_NOTES];
} ric_rings_note_group_t;

typedef struct {
    uint16_t block_samples;
    uint8_t count, overflow;
    ric_rings_note_group_t groups[RIC_RINGS_NOTE_GROUP_CAPACITY];
} ric_rings_note_group_batch_t;

static inline void ric_rings_note_group_batch_init(
    ric_rings_note_group_batch_t *batch, uint32_t block_samples)
{
    if (!batch) return;
    batch->block_samples = block_samples <= 65535u ? (uint16_t)block_samples : 0u;
    batch->count = 0u;
    batch->overflow = 0u;
}

static inline int ric_rings_note_group_valid(
    const ric_rings_note_group_t *group, uint32_t block_samples)
{
    uint32_t i;
    if (!group || !block_samples || block_samples > 65535u ||
        group->sample_offset >= block_samples || !group->owner_id ||
        (group->kind != RIC_RINGS_NOTE_ON &&
         group->kind != RIC_RINGS_NOTE_OFF &&
         group->kind != RIC_RINGS_NOTE_RETRIGGER &&
         group->kind != RIC_RINGS_NOTE_PITCH &&
         group->kind != RIC_RINGS_NOTE_CHORD_SLIDE) ||
        group->source < RIC_RINGS_NOTE_SOURCE_MIDI ||
        group->source > RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR ||
        !group->note_count || group->note_count > RIC_RINGS_NOTE_GROUP_MAX_NOTES ||
        group->velocity > 127u ||
        ((group->kind == RIC_RINGS_NOTE_OFF || group->kind == RIC_RINGS_NOTE_PITCH)
            ? group->velocity != 0u : group->velocity == 0u) ||
        (group->kind == RIC_RINGS_NOTE_PITCH &&
         (group->source != RIC_RINGS_NOTE_SOURCE_SEQUENCER || group->note_count != 1u)) ||
        (group->kind == RIC_RINGS_NOTE_CHORD_SLIDE &&
         group->source != RIC_RINGS_NOTE_SOURCE_SEQUENCER))
        return 0;
    for (i = 0; i < group->note_count; ++i) {
        uint32_t j;
        if (group->notes[i] > 127u) return 0;
        /* A chord is a set of pitches: duplicate entries would double-apply
         * one note transition in consumers that expand the group. */
        for (j = 0; j < i; ++j)
            if (group->notes[j] == group->notes[i]) return 0;
    }
    return 1;
}

/* Stable insertion keeps same-sample release/onset call order intact. */
static inline int ric_rings_note_group_batch_push(
    ric_rings_note_group_batch_t *batch, const ric_rings_note_group_t *group)
{
    uint32_t at;
    if (!batch || batch->overflow ||
        !ric_rings_note_group_valid(group, batch->block_samples)) return 0;
    if (batch->count >= RIC_RINGS_NOTE_GROUP_CAPACITY) {
        batch->count = 0u;
        batch->overflow = 1u;
        return 0;
    }
    at = batch->count;
    while (at && batch->groups[at - 1u].sample_offset > group->sample_offset) {
        batch->groups[at] = batch->groups[at - 1u];
        --at;
    }
    batch->groups[at] = *group;
    batch->count++;
    return 1;
}

#ifdef __cplusplus
}
#endif
#endif
