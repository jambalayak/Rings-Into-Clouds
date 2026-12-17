/* SPDX-License-Identifier: GPL-3.0-only
 * Compact keyboard owner snapshots for the Rings event consumer.
 * Host-testable model only; not connected to live audio.
 */
#ifndef RIC_RINGS_KEYBOARD_OWNER_STATE_H
#define RIC_RINGS_KEYBOARD_OWNER_STATE_H
#include <stdint.h>
#include <string.h>
#include "rings_note_owner_ids.h"
#define RIC_RINGS_KEYBOARD_OWNER_COUNT 27u
#define RIC_RINGS_KEYBOARD_ACTIVE_BYTES 4u
#define RIC_RINGS_KEYBOARD_MAX_NOTES 4u
typedef struct {
    uint8_t active[RIC_RINGS_KEYBOARD_ACTIVE_BYTES];
    uint8_t note_count[RIC_RINGS_KEYBOARD_OWNER_COUNT];
    uint8_t notes[RIC_RINGS_KEYBOARD_OWNER_COUNT][RIC_RINGS_KEYBOARD_MAX_NOTES];
    uint8_t pitch_owners[128u];
} ric_rings_keyboard_owner_state_t;
typedef struct {
    uint8_t key, note_count;
    uint8_t notes[RIC_RINGS_KEYBOARD_MAX_NOTES];
} ric_rings_keyboard_released_owner_t;
enum {
    RIC_RINGS_KEYBOARD_OWNER_OK = 1,
    RIC_RINGS_KEYBOARD_OWNER_DUPLICATE = 0,
    RIC_RINGS_KEYBOARD_OWNER_INVALID = -1,
    RIC_RINGS_KEYBOARD_OWNER_NOT_ACTIVE = -2,
    RIC_RINGS_KEYBOARD_OWNER_CORRUPT = -3
};
static inline void ric_rings_keyboard_owner_state_init(
    ric_rings_keyboard_owner_state_t *s)
{
    if (s) memset(s, 0, sizeof(*s));
}
static inline int ric_rings_keyboard_owner_state_active(
    const ric_rings_keyboard_owner_state_t *s, uint32_t key)
{
    if (!s || key >= RIC_RINGS_KEYBOARD_OWNER_COUNT) return 0;
    return (s->active[key >> 3] & (uint8_t)(1u << (key & 7u))) != 0u;
}
static inline uint8_t ric_rings_keyboard_owner_state_pitch_owners(
    const ric_rings_keyboard_owner_state_t *s, uint32_t note)
{
    if (!s || note >= 128u) return 0u;
    return s->pitch_owners[note];
}
static inline int ric_rings_keyboard_owner_state_on(
    ric_rings_keyboard_owner_state_t *s, uint32_t key,
    const uint8_t *notes, uint32_t n)
{
    uint32_t i, j;
    if (!s || !ric_rings_keyboard_owner_id(key) || !notes || !n ||
        n > RIC_RINGS_KEYBOARD_MAX_NOTES)
        return RIC_RINGS_KEYBOARD_OWNER_INVALID;
    if (ric_rings_keyboard_owner_state_active(s, key))
        return RIC_RINGS_KEYBOARD_OWNER_DUPLICATE;
    for (i = 0; i < n; ++i) {
        if (notes[i] > 127u) return RIC_RINGS_KEYBOARD_OWNER_INVALID;
        for (j = 0; j < i; ++j)
            if (notes[j] == notes[i]) return RIC_RINGS_KEYBOARD_OWNER_INVALID;
        if (s->pitch_owners[notes[i]] == 0xFFu)
            return RIC_RINGS_KEYBOARD_OWNER_CORRUPT;
    }
    s->note_count[key] = (uint8_t)n;
    for (i = 0; i < n; ++i) {
        s->notes[key][i] = notes[i];
        ++s->pitch_owners[notes[i]];
    }
    for (; i < RIC_RINGS_KEYBOARD_MAX_NOTES; ++i)
        s->notes[key][i] = 0u;
    s->active[key >> 3] |= (uint8_t)(1u << (key & 7u));
    return RIC_RINGS_KEYBOARD_OWNER_OK;
}
/* Release returns the exact chord snapshot taken at key-down, even if the
 * live keyboard map or chord settings have changed since then. */
static inline int ric_rings_keyboard_owner_state_off(
    ric_rings_keyboard_owner_state_t *s, uint32_t key,
    ric_rings_keyboard_released_owner_t *out)
{
    uint32_t i, n;
    if (!s || !ric_rings_keyboard_owner_id(key) || !out)
        return RIC_RINGS_KEYBOARD_OWNER_INVALID;
    if (!ric_rings_keyboard_owner_state_active(s, key))
        return RIC_RINGS_KEYBOARD_OWNER_NOT_ACTIVE;
    n = s->note_count[key];
    if (!n || n > RIC_RINGS_KEYBOARD_MAX_NOTES)
        return RIC_RINGS_KEYBOARD_OWNER_CORRUPT;
    out->key = (uint8_t)key;
    out->note_count = (uint8_t)n;
    for (i = 0; i < n; ++i) {
        out->notes[i] = s->notes[key][i];
        if (!s->pitch_owners[out->notes[i]])
            return RIC_RINGS_KEYBOARD_OWNER_CORRUPT;
    }
    for (i = n; i < RIC_RINGS_KEYBOARD_MAX_NOTES; ++i)
        out->notes[i] = 0u;
    for (i = 0; i < n; ++i)
        --s->pitch_owners[out->notes[i]];
    s->active[key >> 3] &= (uint8_t)~(1u << (key & 7u));
    s->note_count[key] = 0u;
    memset(s->notes[key], 0, RIC_RINGS_KEYBOARD_MAX_NOTES);
    return RIC_RINGS_KEYBOARD_OWNER_OK;
}
#endif
