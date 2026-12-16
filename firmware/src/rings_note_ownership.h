/* SPDX-License-Identifier: GPL-3.0-only
 * Host-tested source ownership ledger for the Rings event handoff.
 *
 * This is deliberately not wired into the audio renderer. Producers must
 * supply stable owner IDs and explicit retrigger intent before integration.
 */
#ifndef RIC_RINGS_NOTE_OWNERSHIP_H
#define RIC_RINGS_NOTE_OWNERSHIP_H

#include <stdint.h>
#include "rings_note_event_batch.h"

#define RIC_RINGS_NOTE_OWNER_CAPACITY 64u

enum {
    RIC_RINGS_OWNERSHIP_INVALID = 0u,
    RIC_RINGS_OWNERSHIP_DUPLICATE = 1u,
    RIC_RINGS_OWNERSHIP_HELD = 2u,
    RIC_RINGS_OWNERSHIP_NOTE_ON = 3u,
    RIC_RINGS_OWNERSHIP_RETRIGGER = 4u,
    RIC_RINGS_OWNERSHIP_NOTE_OFF = 5u,
    RIC_RINGS_OWNERSHIP_UNMATCHED_OFF = 6u,
    RIC_RINGS_OWNERSHIP_FULL = 7u
};

typedef struct {
    uint16_t owner_id;
    uint8_t source;
    uint8_t note;
    uint8_t active;
} ric_rings_note_owner_t;

typedef struct {
    uint8_t count;
    uint8_t overflow;
    ric_rings_note_owner_t owners[RIC_RINGS_NOTE_OWNER_CAPACITY];
} ric_rings_note_ownership_t;

static inline void ric_rings_note_ownership_init(
    ric_rings_note_ownership_t *state)
{
    uint32_t i;
    if (!state) return;
    for (i = 0u; i < RIC_RINGS_NOTE_OWNER_CAPACITY; ++i)
        state->owners[i].active = 0u;
    state->count = 0u;
    state->overflow = 0u;
}

/* Owner IDs are local to a source lane. A producer must keep an ID stable
 * from its note-on through its matching note-off. */
static inline uint8_t ric_rings_note_ownership_apply(
    ric_rings_note_ownership_t *state, uint8_t source, uint16_t owner_id,
    uint8_t kind, uint8_t note, uint8_t retrigger)
{
    uint32_t i, free_slot = RIC_RINGS_NOTE_OWNER_CAPACITY;
    uint32_t pitch_owners = 0u;
    int32_t owner_slot = -1;

    if (!state || state->overflow || !owner_id || note > 127u ||
        source < RIC_RINGS_NOTE_SOURCE_MIDI ||
        source > RIC_RINGS_NOTE_SOURCE_ARPEGGIATOR ||
        (kind != RIC_RINGS_NOTE_ON && kind != RIC_RINGS_NOTE_OFF) ||
        retrigger > 1u || (kind == RIC_RINGS_NOTE_OFF && retrigger))
        return RIC_RINGS_OWNERSHIP_INVALID;

    for (i = 0u; i < RIC_RINGS_NOTE_OWNER_CAPACITY; ++i) {
        const ric_rings_note_owner_t *entry = &state->owners[i];
        if (!entry->active) {
            if (free_slot == RIC_RINGS_NOTE_OWNER_CAPACITY) free_slot = i;
            continue;
        }
        if (entry->note == note) ++pitch_owners;
        if (entry->source == source && entry->owner_id == owner_id &&
            entry->note == note) owner_slot = (int32_t)i;
    }

    if (kind == RIC_RINGS_NOTE_ON) {
        if (owner_slot >= 0)
            return retrigger ? RIC_RINGS_OWNERSHIP_RETRIGGER :
                               RIC_RINGS_OWNERSHIP_DUPLICATE;
        if (free_slot == RIC_RINGS_NOTE_OWNER_CAPACITY) {
            state->overflow = 1u;
            state->count = 0u;
            return RIC_RINGS_OWNERSHIP_FULL;
        }
        state->owners[free_slot].owner_id = owner_id;
        state->owners[free_slot].source = source;
        state->owners[free_slot].note = note;
        state->owners[free_slot].active = 1u;
        ++state->count;
        return pitch_owners ? RIC_RINGS_OWNERSHIP_HELD :
                              RIC_RINGS_OWNERSHIP_NOTE_ON;
    }

    if (owner_slot < 0) return RIC_RINGS_OWNERSHIP_UNMATCHED_OFF;
    state->owners[owner_slot].active = 0u;
    --state->count;
    return pitch_owners > 1u ? RIC_RINGS_OWNERSHIP_HELD :
                               RIC_RINGS_OWNERSHIP_NOTE_OFF;
}

/* Panic/transport reset invalidates every owner. The caller must pair this
 * with an explicit renderer-wide release action; this helper emits no audio. */
static inline void ric_rings_note_ownership_clear(
    ric_rings_note_ownership_t *state)
{
    uint32_t i;
    if (!state) return;
    for (i = 0u; i < RIC_RINGS_NOTE_OWNER_CAPACITY; ++i)
        state->owners[i].active = 0u;
    state->count = 0u;
    state->overflow = 0u;
}

#endif
