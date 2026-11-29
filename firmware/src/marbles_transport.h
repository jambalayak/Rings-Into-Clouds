/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: bounded Marbles transport/event scheduler.
 * This is a host-testable timing adapter only; it does not emit audio or notes. */
#ifndef RIC_MARBLES_TRANSPORT_H
#define RIC_MARBLES_TRANSPORT_H
#include <stdint.h>

#define MARBLES_EXTERNAL_PULSES_PER_STEP 6u /* MIDI clock: 24 PPQN, one event per 16th */

typedef struct {
    uint32_t remaining_samples;
    uint32_t interval_samples;
    uint8_t running;
    uint8_t external;
    uint8_t external_phase;
} marbles_transport_t;

static inline void marbles_transport_init(marbles_transport_t *t)
{
    if (!t) return;
    t->remaining_samples = 0u;
    t->interval_samples = 0u;
    t->running = 0u;
    t->external = 0u;
    t->external_phase = 0u;
}

static inline void marbles_transport_start(marbles_transport_t *t)
{
    if (!t) return;
    t->running = 1u;
    t->remaining_samples = 0u;
    t->interval_samples = 0u;
    t->external_phase = 0u;
}

static inline void marbles_transport_stop(marbles_transport_t *t)
{
    if (!t) return;
    t->running = 0u;
    t->remaining_samples = 0u;
    t->interval_samples = 0u;
    t->external_phase = 0u;
}

static inline void marbles_transport_set_external(marbles_transport_t *t, uint8_t external)
{
    if (!t) return;
    external = (uint8_t)(external != 0u);
    if (t->external != external) {
        t->external = external;
        t->remaining_samples = 0u;
        t->interval_samples = 0u;
        t->external_phase = 0u;
    }
}

/* Advance by elapsed audio samples and a count of newly received MIDI clock
 * pulses. Internal mode uses interval_samples; external mode has priority and
 * emits one event per six MIDI clocks. Returns a saturated event count.
 * The caller owns RUN/STOP and decides what to do with events. */
static inline uint8_t marbles_transport_advance(marbles_transport_t *t,
                                                uint32_t elapsed_samples,
                                                uint32_t interval_samples,
                                                uint32_t external_pulses)
{
    uint32_t due = 0u;
    if (!t || !t->running) return 0u;
    if (t->external) {
        uint64_t total = (uint64_t)t->external_phase + external_pulses;
        uint64_t count = total / MARBLES_EXTERNAL_PULSES_PER_STEP;
        due = count > 255u ? 255u : (uint32_t)count;
        t->external_phase = (uint8_t)(total % MARBLES_EXTERNAL_PULSES_PER_STEP);
    } else {
        uint32_t rem;
        if (!interval_samples) return 0u;
        if (!t->interval_samples) {
            t->interval_samples = interval_samples;
            t->remaining_samples = interval_samples;
        } else if (t->interval_samples != interval_samples) {
            uint64_t scaled = (uint64_t)t->remaining_samples * interval_samples;
            t->remaining_samples = (uint32_t)((scaled + t->interval_samples / 2u) / t->interval_samples);
            if (!t->remaining_samples) t->remaining_samples = 1u;
            t->interval_samples = interval_samples;
        }
        if (elapsed_samples < t->remaining_samples) {
            t->remaining_samples -= elapsed_samples;
            return 0u;
        }
        rem = elapsed_samples - t->remaining_samples;
        due = 1u + rem / interval_samples;
        t->remaining_samples = interval_samples - rem % interval_samples;
    }
    return (uint8_t)(due > 255u ? 255u : due);
}

/* Saturating backlog for due generator events. The ISR consumes at most one
 * item per audio block; excess events are retained instead of loop-drained. */
typedef struct { uint16_t pending; } marbles_event_queue_t;
static inline void marbles_event_queue_init(marbles_event_queue_t *q)
{
    if (q) q->pending = 0u;
}
static inline void marbles_event_queue_add(marbles_event_queue_t *q, uint8_t due)
{
    uint32_t total;
    if (!q || !due) return;
    total = (uint32_t)q->pending + due;
    q->pending = (uint16_t)(total > 65535u ? 65535u : total);
}
static inline uint8_t marbles_event_queue_take(marbles_event_queue_t *q)
{
    if (!q || !q->pending) return 0u;
    q->pending--;
    return 1u;
}
#endif
