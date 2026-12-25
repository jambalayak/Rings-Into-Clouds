/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef RIC_RINGS_PITCH_HISTORY_H
#define RIC_RINGS_PITCH_HISTORY_H
#include <stdint.h>
#define RIC_PITCH_HISTORY_CAPACITY 16u
typedef struct {
    uint16_t offset[RIC_PITCH_HISTORY_CAPACITY];
    uint8_t note[RIC_PITCH_HISTORY_CAPACITY];
    uint8_t count, initial;
} ric_pitch_history_t;
static inline void ric_pitch_history_begin(ric_pitch_history_t *h, uint8_t initial)
{
    h->count = 0u;
    h->initial = initial;
}
/* Accept events in any producer order; last publication wins at equal offset.
 * Overflow is explicit so the caller can fail closed rather than use stale pitch. */
static inline int ric_pitch_history_add(ric_pitch_history_t *h, uint32_t offset, uint8_t note)
{
    uint32_t i;
    if (offset > UINT16_MAX || note > 127u) return 0;
    for (i = 0u; i < h->count && h->offset[i] < offset; ++i) {}
    if (i < h->count && h->offset[i] == offset) {
        h->note[i] = note;
        return 1;
    }
    if (h->count >= RIC_PITCH_HISTORY_CAPACITY) return 0;
    /* Keep chronological order without a second history buffer or sort pass. */
    for (uint32_t j = h->count; j > i; --j) {
        h->offset[j] = h->offset[j - 1u];
        h->note[j] = h->note[j - 1u];
    }
    h->offset[i] = (uint16_t)offset;
    h->note[i] = note;
    ++h->count;
    return 1;
}
static inline uint8_t ric_pitch_history_at(const ric_pitch_history_t *h, uint32_t offset)
{
    uint32_t i = h->count;
    while (i)
        if (h->offset[--i] <= offset) return h->note[i];
    return h->initial;
}
#endif
