/* SPDX-License-Identifier: GPL-3.0-only
 * Shared pitch reference counts for the Rings event consumer.
 *
 * Source ledgers remain authoritative for (source, owner) identity and saved
 * chord snapshots. This small aggregate is updated only after a source ledger
 * accepts a new owner transition. It lets all source lanes share one answer to
 * "is this pitch still logically held?" without duplicating owner records.
 *
 * Host-tested model only: not connected to live audio.
 */
#ifndef RIC_RINGS_PITCH_REFCOUNTS_H
#define RIC_RINGS_PITCH_REFCOUNTS_H

#include <stdint.h>

#define RIC_RINGS_PITCH_REFCOUNT_NOTES 128u
#define RIC_RINGS_PITCH_REFCOUNT_MAX_GROUP 4u

enum {
    RIC_RINGS_PITCH_REFCOUNT_OK = 1,
    RIC_RINGS_PITCH_REFCOUNT_INVALID = 0,
    RIC_RINGS_PITCH_REFCOUNT_OVERFLOW = -1,
    RIC_RINGS_PITCH_REFCOUNT_UNDERFLOW = -2,
    RIC_RINGS_PITCH_TRANSITION_ACQUIRE = 1,
    RIC_RINGS_PITCH_TRANSITION_RELEASE = 2,
    RIC_RINGS_PITCH_TRANSITION_NO_CHANGE = 3
};

typedef struct {
    uint16_t count[RIC_RINGS_PITCH_REFCOUNT_NOTES];
} ric_rings_pitch_refcounts_t;

static inline void ric_rings_pitch_refcounts_init(
    ric_rings_pitch_refcounts_t *state)
{
    uint32_t i;
    if (!state) return;
    for (i = 0u; i < RIC_RINGS_PITCH_REFCOUNT_NOTES; ++i)
        state->count[i] = 0u;
}

/* Apply one complete chord transition atomically. The caller must first
 * validate source+owner identity and call ACQUIRE only for a newly accepted
 * owner, RELEASE for its matching saved chord, and NO_CHANGE for duplicate
 * ON or retrigger.
 * Duplicate pitches inside one group are rejected rather than counted twice.
 */
static inline int ric_rings_pitch_refcounts_apply(
    ric_rings_pitch_refcounts_t *state, const uint8_t *notes,
    uint32_t note_count, uint8_t transition)
{
    uint32_t i, j;
    if (!state || !notes || !note_count ||
        note_count > RIC_RINGS_PITCH_REFCOUNT_MAX_GROUP ||
        (transition != RIC_RINGS_PITCH_TRANSITION_ACQUIRE &&
         transition != RIC_RINGS_PITCH_TRANSITION_RELEASE &&
         transition != RIC_RINGS_PITCH_TRANSITION_NO_CHANGE))
        return RIC_RINGS_PITCH_REFCOUNT_INVALID;

    /* Validate the whole group before mutating any pitch count. */
    for (i = 0u; i < note_count; ++i) {
        if (notes[i] >= RIC_RINGS_PITCH_REFCOUNT_NOTES)
            return RIC_RINGS_PITCH_REFCOUNT_INVALID;
        for (j = 0u; j < i; ++j)
            if (notes[i] == notes[j])
                return RIC_RINGS_PITCH_REFCOUNT_INVALID;
        if (transition == RIC_RINGS_PITCH_TRANSITION_ACQUIRE) {
            if (state->count[notes[i]] == UINT16_MAX)
                return RIC_RINGS_PITCH_REFCOUNT_OVERFLOW;
        } else if (transition == RIC_RINGS_PITCH_TRANSITION_RELEASE &&
                   !state->count[notes[i]]) {
            return RIC_RINGS_PITCH_REFCOUNT_UNDERFLOW;
        }
    }

    if (transition == RIC_RINGS_PITCH_TRANSITION_NO_CHANGE)
        return RIC_RINGS_PITCH_REFCOUNT_OK;
    for (i = 0u; i < note_count; ++i) {
        if (transition == RIC_RINGS_PITCH_TRANSITION_ACQUIRE)
            ++state->count[notes[i]];
        else
            --state->count[notes[i]];
    }
    return RIC_RINGS_PITCH_REFCOUNT_OK;
}

static inline uint16_t ric_rings_pitch_refcounts_get(
    const ric_rings_pitch_refcounts_t *state, uint32_t note)
{
    if (!state || note >= RIC_RINGS_PITCH_REFCOUNT_NOTES) return 0u;
    return state->count[note];
}

static inline int ric_rings_pitch_refcounts_held(
    const ric_rings_pitch_refcounts_t *state, uint32_t note)
{
    return ric_rings_pitch_refcounts_get(state, note) != 0u;
}

#endif
