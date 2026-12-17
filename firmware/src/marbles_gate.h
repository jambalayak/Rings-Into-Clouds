/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: bounded Marbles gate-duration adapter.
 * Domain-neutral: callers supply audio samples (internal clock) or MIDI-clock
 * pulses (external clock). It never converts between those time domains. */
#ifndef RIC_MARBLES_GATE_H
#define RIC_MARBLES_GATE_H
#include <stdint.h>

typedef struct {
    uint32_t remaining;
    uint8_t active;
} marbles_gate_t;

static inline void marbles_gate_init(marbles_gate_t *g)
{
    if (!g) return;
    g->remaining = 0u;
    g->active = 0u;
}

/* A generated gate occupies half its event interval, rounded up. A false
 * gate leaves any currently active gate untouched; a true gate retriggers it. */
static inline void marbles_gate_trigger(marbles_gate_t *g, uint8_t gate,
                                         uint32_t event_interval)
{
    if (!g || !gate || !event_interval) return;
    g->remaining = event_interval / 2u + (event_interval & 1u);
    g->active = 1u;
}

/* Advance in the caller's current clock domain. Returns one on the falling
 * edge; callers must translate that edge to Rings note-off in the same domain. */
static inline uint8_t marbles_gate_advance(marbles_gate_t *g, uint32_t elapsed)
{
    if (!g || !g->active || !elapsed) return 0u;
    if (elapsed < g->remaining) {
        g->remaining -= elapsed;
        return 0u;
    }
    g->remaining = 0u;
    g->active = 0u;
    return 1u;
}

static inline uint8_t marbles_gate_cancel(marbles_gate_t *g)
{
    uint8_t was_active;
    if (!g) return 0u;
    was_active = g->active;
    g->remaining = 0u;
    g->active = 0u;
    return was_active;
}
#endif
