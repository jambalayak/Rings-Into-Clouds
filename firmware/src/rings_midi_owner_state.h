/* SPDX-License-Identifier: GPL-3.0-only
 * Compact MIDI owner state for preserving saved chord expansions.
 * Host-testable model only; not connected to live audio.
 */
#ifndef RIC_RINGS_MIDI_OWNER_STATE_H
#define RIC_RINGS_MIDI_OWNER_STATE_H
#include <stdint.h>
#include <string.h>
#include "rings_midi_bulk_release.h"
#include "rings_note_owner_ids.h"
#define RIC_RINGS_MIDI_OWNER_COUNT 2048u
#define RIC_RINGS_MIDI_OWNER_BITS 256u
#define RIC_RINGS_MIDI_PITCH_COUNT 128u
#define RIC_RINGS_MIDI_CHORD_EXCEPTIONS 24u
#define RIC_RINGS_MIDI_OWNER_MAX_NOTES 4u
typedef struct {
    uint16_t owner_id;
    uint8_t note_count;
    uint8_t notes[RIC_RINGS_MIDI_OWNER_MAX_NOTES];
} ric_rings_midi_chord_exception_t;
typedef struct {
    uint8_t active[RIC_RINGS_MIDI_OWNER_BITS];
    uint16_t pitch_owners[RIC_RINGS_MIDI_PITCH_COUNT];
    ric_rings_midi_chord_exception_t chord[RIC_RINGS_MIDI_CHORD_EXCEPTIONS];
} ric_rings_midi_owner_state_t;
typedef struct {
    uint8_t channel, source_note, note_count;
    uint8_t notes[RIC_RINGS_MIDI_OWNER_MAX_NOTES];
} ric_rings_midi_released_owner_t;
enum {
    RIC_RINGS_MIDI_OWNER_OK = 1,
    RIC_RINGS_MIDI_OWNER_DUPLICATE = 0,
    RIC_RINGS_MIDI_OWNER_INVALID = -1,
    RIC_RINGS_MIDI_OWNER_NOT_ACTIVE = -2,
    RIC_RINGS_MIDI_OWNER_FULL = -3,
    RIC_RINGS_MIDI_OWNER_CORRUPT = -4
};
static inline void ric_rings_midi_owner_state_init(ric_rings_midi_owner_state_t *s)
{
    if (s) memset(s, 0, sizeof(*s));
}
static inline uint16_t ric_rings_midi_owner_state_pitch_owners(
    const ric_rings_midi_owner_state_t *s, uint32_t note)
{
    if (!s || note >= RIC_RINGS_MIDI_PITCH_COUNT) return 0u;
    return s->pitch_owners[note];
}
static inline int ric_rings_midi_owner_state_active(
    const ric_rings_midi_owner_state_t *s, uint32_t ch, uint32_t src)
{
    uint16_t id = ric_rings_midi_owner_id(ch, src);
    uint32_t bit;
    if (!s || !id) return 0;
    bit = (uint32_t)id - 1u;
    return (s->active[bit >> 3] & (uint8_t)(1u << (bit & 7u))) != 0u;
}
static inline int ric_rings_midi_owner_state_on(
    ric_rings_midi_owner_state_t *s, uint32_t ch, uint32_t src,
    const uint8_t *notes, uint32_t n)
{
    uint16_t id = ric_rings_midi_owner_id(ch, src);
    uint32_t i, j, bit, slot = RIC_RINGS_MIDI_CHORD_EXCEPTIONS;
    int exceptional;
    if (!s || !id || !notes || !n || n > RIC_RINGS_MIDI_OWNER_MAX_NOTES)
        return RIC_RINGS_MIDI_OWNER_INVALID;
    for (i = 0; i < n; ++i) {
        if (notes[i] > 127u) return RIC_RINGS_MIDI_OWNER_INVALID;
        for (j = 0; j < i; ++j)
            if (notes[j] == notes[i]) return RIC_RINGS_MIDI_OWNER_INVALID;
    }
    for (i = 0; i < n; ++i)
        if (s->pitch_owners[notes[i]] == 0xFFFFu)
            return RIC_RINGS_MIDI_OWNER_FULL;
    bit = (uint32_t)id - 1u;
    if (s->active[bit >> 3] & (uint8_t)(1u << (bit & 7u)))
        return RIC_RINGS_MIDI_OWNER_DUPLICATE;
    exceptional = n != 1u || notes[0] != src;
    if (exceptional) {
        for (i = 0; i < RIC_RINGS_MIDI_CHORD_EXCEPTIONS; ++i)
            if (!s->chord[i].owner_id) { slot = i; break; }
        if (slot == RIC_RINGS_MIDI_CHORD_EXCEPTIONS)
            return RIC_RINGS_MIDI_OWNER_FULL;
        s->chord[slot].owner_id = id;
        s->chord[slot].note_count = (uint8_t)n;
        for (i = 0; i < n; ++i) s->chord[slot].notes[i] = notes[i];
    }
    s->active[bit >> 3] |= (uint8_t)(1u << (bit & 7u));
    for (i = 0; i < n; ++i) ++s->pitch_owners[notes[i]];
    return RIC_RINGS_MIDI_OWNER_OK;
}
static inline int ric_rings_midi_owner_state_off(
    ric_rings_midi_owner_state_t *s, uint32_t ch, uint32_t src,
    ric_rings_midi_released_owner_t *out)
{
    uint16_t id = ric_rings_midi_owner_id(ch, src);
    uint32_t bit, i, exception_slot = RIC_RINGS_MIDI_CHORD_EXCEPTIONS;
    if (!s || !id || !out) return RIC_RINGS_MIDI_OWNER_INVALID;
    bit = (uint32_t)id - 1u;
    if (!(s->active[bit >> 3] & (uint8_t)(1u << (bit & 7u))))
        return RIC_RINGS_MIDI_OWNER_NOT_ACTIVE;
    out->channel = (uint8_t)ch;
    out->source_note = (uint8_t)src;
    out->note_count = 1u;
    out->notes[0] = (uint8_t)src;
    for (i = 1u; i < RIC_RINGS_MIDI_OWNER_MAX_NOTES; ++i) out->notes[i] = 0u;
    for (i = 0; i < RIC_RINGS_MIDI_CHORD_EXCEPTIONS; ++i) {
        const ric_rings_midi_chord_exception_t *e = &s->chord[i];
        if (e->owner_id != id) continue;
        if (!e->note_count || e->note_count > RIC_RINGS_MIDI_OWNER_MAX_NOTES)
            return RIC_RINGS_MIDI_OWNER_CORRUPT;
        exception_slot = i;
        out->note_count = e->note_count;
        for (uint32_t j = 0; j < e->note_count; ++j) out->notes[j] = e->notes[j];
        break;
    }
    /* Validate the entire release before mutating any counter or owner bit. */
    for (i = 0; i < out->note_count; ++i)
        if (!s->pitch_owners[out->notes[i]])
            return RIC_RINGS_MIDI_OWNER_CORRUPT;
    for (i = 0; i < out->note_count; ++i)
        --s->pitch_owners[out->notes[i]];
    if (exception_slot != RIC_RINGS_MIDI_CHORD_EXCEPTIONS) {
        s->chord[exception_slot].owner_id = 0u;
        s->chord[exception_slot].note_count = 0u;
    }
    s->active[bit >> 3] &= (uint8_t)~(1u << (bit & 7u));
    return RIC_RINGS_MIDI_OWNER_OK;
}
/* Preflight a complete bulk release before applying any of its owners.
 * This catches stale bits or a damaged chord snapshot before a caller starts
 * dispatching note-offs, preventing a partial pedal-up/route transition. */
static inline int ric_rings_midi_owner_state_mask_valid(
    const ric_rings_midi_owner_state_t *s,
    const ric_rings_midi_bulk_release_t *mask, uint32_t block_samples)
{
    uint32_t src, pitch;
    if (!s || !ric_rings_midi_bulk_release_valid(mask, block_samples))
        return 0;
    for (src = 0; src < 128u; ++src) {
        uint16_t id;
        uint32_t bit, i, n = 1u;
        const ric_rings_midi_chord_exception_t *exception = 0;
        if (!ric_rings_midi_owner_mask_has(mask->owners, src))
            continue;
        id = ric_rings_midi_owner_id(mask->channel, src);
        if (!id) return 0;
        bit = (uint32_t)id - 1u;
        if (!(s->active[bit >> 3] & (uint8_t)(1u << (bit & 7u))))
            return 0;
        for (i = 0; i < RIC_RINGS_MIDI_CHORD_EXCEPTIONS; ++i)
            if (s->chord[i].owner_id == id) {
                exception = &s->chord[i];
                break;
            }
        if (exception) {
            if (!exception->note_count ||
                exception->note_count > RIC_RINGS_MIDI_OWNER_MAX_NOTES)
                return 0;
            n = exception->note_count;
            for (i = 0; i < n; ++i) {
                uint32_t j;
                if (exception->notes[i] > 127u) return 0;
                for (j = 0; j < i; ++j)
                    if (exception->notes[j] == exception->notes[i]) return 0;
            }
        }
    }
    /* Count the whole mask's decrements per output pitch before any mutation. */
    for (pitch = 0; pitch < 128u; ++pitch) {
        uint32_t needed = 0u;
        for (src = 0; src < 128u; ++src) {
            uint16_t id;
            uint32_t bit, i, n = 1u;
            const ric_rings_midi_chord_exception_t *exception = 0;
            if (!ric_rings_midi_owner_mask_has(mask->owners, src))
                continue;
            id = ric_rings_midi_owner_id(mask->channel, src);
            bit = (uint32_t)id - 1u;
            (void)bit; /* active bits and exception structure were checked above */
            for (i = 0; i < RIC_RINGS_MIDI_CHORD_EXCEPTIONS; ++i)
                if (s->chord[i].owner_id == id) {
                    exception = &s->chord[i];
                    break;
                }
            if (exception) {
                n = exception->note_count;
                for (i = 0; i < n; ++i)
                    if (exception->notes[i] == pitch) ++needed;
            } else if (src == pitch) {
                ++needed;
            }
        }
        if (needed > s->pitch_owners[pitch])
            return 0;
    }
    return 1;
}

/* Iterate set bits after mask_valid has preflighted the complete release.
 * It resolves source identity to the saved ON pitch set, not current controls. */
static inline int ric_rings_midi_owner_state_release_mask_note(
    ric_rings_midi_owner_state_t *s, const ric_rings_midi_bulk_release_t *mask,
    uint32_t src, ric_rings_midi_released_owner_t *out)
{
    if (!ric_rings_midi_bulk_release_valid(mask, 65535u) || src >= 128u ||
        !ric_rings_midi_owner_mask_has(mask->owners, src))
        return RIC_RINGS_MIDI_OWNER_INVALID;
    return ric_rings_midi_owner_state_off(s, mask->channel, src, out);
}
#endif
