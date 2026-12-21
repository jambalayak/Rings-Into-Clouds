/* SPDX-License-Identifier: GPL-3.0-only
 * Deterministic single-pitch reduction for the pinned Rings Part API.
 */
#ifndef RIC_RINGS_PITCH_REDUCER_H
#define RIC_RINGS_PITCH_REDUCER_H

#include <stdint.h>
#include "rings_note_group_batch.h"
#include "rings_midi_bulk_release.h"
#include "rings_note_owner_ids.h"

#define RIC_RINGS_PITCH_OWNER_CAPACITY 64u

typedef struct {
    uint16_t owner_id;
    uint32_t age;
    uint8_t source, note, velocity, active;
} ric_rings_pitch_owner_t;

typedef struct {
    uint16_t owner_id;
    uint32_t age;
    uint8_t source, note, velocity, valid;
} ric_rings_pitch_selection_t;

typedef struct {
    uint8_t count, overflow;
    uint32_t age_next;
    ric_rings_pitch_selection_t selected;
    ric_rings_pitch_owner_t owners[RIC_RINGS_PITCH_OWNER_CAPACITY];
} ric_rings_pitch_reducer_t;

typedef struct {
    uint8_t valid, note, velocity;
    uint8_t selection_changed, pitch_changed, articulate;
    uint8_t source;
    uint16_t owner_id;
} ric_rings_pitch_result_t;

static inline void ric_rings_pitch_reducer_init(ric_rings_pitch_reducer_t *s)
{
    uint32_t i;
    if (!s) return;
    s->count = s->overflow = 0u;
    s->age_next = 0u;
    s->selected.valid = 0u;
    s->selected.owner_id = 0u;
    s->selected.age = 0u;
    s->selected.source = s->selected.note = s->selected.velocity = 0u;
    for (i = 0u; i < RIC_RINGS_PITCH_OWNER_CAPACITY; ++i)
        s->owners[i].active = 0u;
}

static inline int ric_rings_pitch_selection_equal(
    const ric_rings_pitch_selection_t *a,
    const ric_rings_pitch_selection_t *b)
{
    return a->valid == b->valid &&
        (!a->valid || (a->source == b->source &&
         a->owner_id == b->owner_id && a->note == b->note &&
         a->velocity == b->velocity));
}

static inline void ric_rings_pitch_reducer_select(ric_rings_pitch_reducer_t *s)
{
    uint32_t i;
    ric_rings_pitch_selection_t best = {0u, 0u, 0u, 0u, 0u, 0u};
    for (i = 0u; i < RIC_RINGS_PITCH_OWNER_CAPACITY; ++i) {
        const ric_rings_pitch_owner_t *o = &s->owners[i];
        if (!o->active) continue;
        if (!best.valid || o->age > best.age ||
            (o->age == best.age && o->note > best.note)) {
            best.valid = 1u;
            best.owner_id = o->owner_id;
            best.age = o->age;
            best.source = o->source;
            best.note = o->note;
            best.velocity = o->velocity;
        }
    }
    s->selected = best;
}

static inline void ric_rings_pitch_reducer_result(
    const ric_rings_pitch_selection_t *before,
    const ric_rings_pitch_reducer_t *after, uint8_t articulate,
    ric_rings_pitch_result_t *out)
{
    if (!out) return;
    out->valid = after->selected.valid;
    out->note = after->selected.note;
    out->velocity = after->selected.velocity;
    out->source = after->selected.source;
    out->owner_id = after->selected.owner_id;
    out->selection_changed = (uint8_t)!ric_rings_pitch_selection_equal(
        before, &after->selected);
    out->pitch_changed = (uint8_t)(before->valid != after->selected.valid ||
        (before->valid && after->selected.valid &&
         before->note != after->selected.note));
    out->articulate = (uint8_t)(articulate && after->selected.valid &&
        (after->selected.source == out->source) &&
        (after->selected.owner_id == out->owner_id));
}

static inline int ric_rings_pitch_reducer_apply_group(
    ric_rings_pitch_reducer_t *state,
    const ric_rings_note_group_t *group,
    uint32_t block_samples,
    ric_rings_pitch_result_t *result)
{
    ric_rings_pitch_reducer_t next;
    ric_rings_pitch_selection_t before;
    uint32_t i, j;
    uint32_t group_age;
    uint8_t articulate = 0u;
    if (!state || !group || state->overflow ||
        !ric_rings_note_group_valid(group, block_samples)) return 0;
    next = *state;
    before = state->selected;

    /* RETRIGGER is all-or-nothing: every chord member must already be owned. */
    if (group->kind == RIC_RINGS_NOTE_RETRIGGER) {
        for (i = 0u; i < group->note_count; ++i) {
            uint8_t found = 0u;
            for (j = 0u; j < RIC_RINGS_PITCH_OWNER_CAPACITY; ++j) {
                const ric_rings_pitch_owner_t *o = &next.owners[j];
                if (o->active && o->source == group->source &&
                    o->owner_id == group->owner_id &&
                    o->note == group->notes[i]) { found = 1u; break; }
            }
            if (!found) return 0;
        }
    }

    group_age = ++next.age_next;
    for (i = 0u; i < group->note_count; ++i) {
        const uint8_t note = group->notes[i];
        int32_t found = -1, free_slot = -1;
        for (j = 0u; j < RIC_RINGS_PITCH_OWNER_CAPACITY; ++j) {
            ric_rings_pitch_owner_t *o = &next.owners[j];
            if (!o->active) { if (free_slot < 0) free_slot = (int32_t)j; continue; }
            if (o->source == group->source && o->owner_id == group->owner_id &&
                o->note == note) { found = (int32_t)j; break; }
        }
        if (group->kind == RIC_RINGS_NOTE_OFF) {
            if (found >= 0) {
                next.owners[found].active = 0u;
                --next.count;
            }
        } else if (found >= 0) {
            if (group->kind == RIC_RINGS_NOTE_RETRIGGER) {
                next.owners[found].age = group_age;
                next.owners[found].velocity = group->velocity;
                articulate = 1u;
            }
        } else {
            if (group->kind == RIC_RINGS_NOTE_RETRIGGER ||
                free_slot < 0 || next.count >= RIC_RINGS_PITCH_OWNER_CAPACITY) {
                uint32_t k;
                state->overflow = 1u;
                state->count = 0u;
                state->selected.valid = 0u;
                for (k = 0u; k < RIC_RINGS_PITCH_OWNER_CAPACITY; ++k)
                    state->owners[k].active = 0u;
                return 0;
            }
            next.owners[free_slot].owner_id = group->owner_id;
            next.owners[free_slot].source = group->source;
            next.owners[free_slot].note = note;
            next.owners[free_slot].velocity = group->velocity;
            next.owners[free_slot].age = group_age;
            next.owners[free_slot].active = 1u;
            ++next.count;
            articulate = 1u;
        }
    }
    ric_rings_pitch_reducer_select(&next);
    ric_rings_pitch_reducer_result(&before, &next, articulate, result);
    *state = next;
    return 1;
}

static inline int ric_rings_pitch_reducer_midi_release(
    ric_rings_pitch_reducer_t *state,
    const ric_rings_midi_bulk_release_t *event,
    uint32_t block_samples,
    ric_rings_pitch_result_t *result)
{
    ric_rings_pitch_reducer_t next;
    ric_rings_pitch_selection_t before;
    uint32_t i;
    if (!state || !event || state->overflow ||
        !ric_rings_midi_bulk_release_valid(event, block_samples)) return 0;
    next = *state;
    before = state->selected;
    for (i = 0u; i < RIC_RINGS_PITCH_OWNER_CAPACITY; ++i) {
        ric_rings_pitch_owner_t *o = &next.owners[i];
        uint16_t owner;
        if (!o->active || o->source != RIC_RINGS_NOTE_SOURCE_MIDI) continue;
        {
            const uint16_t first = (uint16_t)(event->channel * 128u + 1u);
            const uint16_t last = (uint16_t)(first + 127u);
            if (o->owner_id < first || o->owner_id > last) continue;
            owner = (uint16_t)(o->owner_id - first);
        }
        if (ric_rings_midi_owner_mask_has(event->owners, owner)) {
            o->active = 0u;
            --next.count;
        }
    }
    ric_rings_pitch_reducer_select(&next);
    ric_rings_pitch_reducer_result(&before, &next, 0u, result);
    *state = next;
    return 1;
}

static inline void ric_rings_pitch_reducer_release_all(
    ric_rings_pitch_reducer_t *state, ric_rings_pitch_result_t *result)
{
    ric_rings_pitch_selection_t before;
    uint32_t i;
    if (!state) return;
    before = state->selected;
    for (i = 0u; i < RIC_RINGS_PITCH_OWNER_CAPACITY; ++i)
        state->owners[i].active = 0u;
    state->count = 0u;
    state->overflow = 0u;
    ric_rings_pitch_reducer_select(state);
    ric_rings_pitch_reducer_result(&before, state, 0u, result);
}

#endif
