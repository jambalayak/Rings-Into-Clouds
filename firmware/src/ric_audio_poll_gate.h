/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef RIC_AUDIO_POLL_GATE_H
#define RIC_AUDIO_POLL_GATE_H
#include <stdint.h>
#define RIC_AUDIO_POLL_NO_HALF 2u
/* Only call after a real peripheral half-pending observation. Do not infer
 * missed halves or replay ambiguous epochs if polling was delayed. */
static inline int ric_audio_poll_accept(uint8_t *last, uint32_t half)
{
    if (!last || half > 1u || *last > RIC_AUDIO_POLL_NO_HALF || *last == half)
        return 0;
    *last = (uint8_t)half;
    return 1;
}
/* Observe the free half even when no interrupt is pending. An observed
 * transition is usable only if the two reads are less than one half apart.
 * The earlier read's *start* is a conservative lower bound on the boundary.
 * A sticky pending bit or a same-half reading alone proves no freshness. */
typedef struct {
    uint32_t sample_start, epoch_start;
    uint8_t half, seen, known;
} ric_audio_poll_clock_t;

static inline void ric_audio_poll_observe(ric_audio_poll_clock_t *clock,
    uint32_t half, uint32_t before, uint32_t after, uint32_t period)
{
    if (half > 1u || !period || after - before >= period) {
        clock->seen = clock->known = 0u;
        return;
    }
    if (!clock->seen || after - clock->sample_start >= period) {
        clock->known = 0u;
    } else if (half != clock->half) {
        clock->epoch_start = clock->sample_start;
        clock->known = 1u;
    } else if (clock->known && after - clock->epoch_start >= period) {
        clock->known = 0u;
    }
    clock->sample_start = before;
    clock->half = (uint8_t)half;
    clock->seen = 1u;
}

/* Snapshot the accepted epoch: a later pair of flips cannot re-authorize
 * an old staged half, even if the hardware half bit is the same again. */
static inline int ric_audio_poll_window(const ric_audio_poll_clock_t *clock,
    uint32_t half, uint32_t epoch, uint32_t now,
    uint32_t period, uint32_t reserve)
{
    return clock->known && clock->half == half && clock->epoch_start == epoch &&
           reserve < period && now - epoch < period - reserve;
}
#endif
