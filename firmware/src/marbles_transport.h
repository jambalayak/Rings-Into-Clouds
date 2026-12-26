/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: bounded Marbles transport/event scheduler.
 * This is a host-testable timing adapter only; it does not emit audio or notes. */
#ifndef RIC_MARBLES_TRANSPORT_H
#define RIC_MARBLES_TRANSPORT_H
#include <stdint.h>
#include "rings_midi_transport_timeline.h"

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

static inline void marbles_transport_reset_external_phase(marbles_transport_t *t)
{
    if (t) t->external_phase = 0u;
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

/* Sample-positioned transport API. Offsets are zero-based within the elapsed
 * block. The caller must provide capacity for the maximum number of events
 * possible in that block; the returned value is the number written.
 *
 * External MIDI callers must preserve the sample position of each accepted
 * F8 pulse and pass those positions in pulse_offsets. A pulse count alone
 * cannot provide sample-accurate external timing. */
static inline uint8_t marbles_transport_advance_internal_timed(
    marbles_transport_t *t, uint32_t elapsed_samples,
    uint32_t interval_samples, uint32_t *event_offsets, uint8_t capacity)
{
    uint32_t rem, due, i, first;
    uint32_t old_remaining, old_interval;
    if (!t || !t->running || t->external || !interval_samples ||
        !elapsed_samples || !event_offsets || !capacity) return 0u;
    old_remaining = t->remaining_samples;
    old_interval = t->interval_samples;
    if (!t->interval_samples) {
        t->interval_samples = interval_samples;
        t->remaining_samples = interval_samples;
    } else if (t->interval_samples != interval_samples) {
        uint64_t scaled = (uint64_t)t->remaining_samples * interval_samples;
        t->remaining_samples = (uint32_t)((scaled + t->interval_samples / 2u) /
                                           t->interval_samples);
        if (!t->remaining_samples) t->remaining_samples = 1u;
        t->interval_samples = interval_samples;
    }
    if (elapsed_samples < t->remaining_samples) {
        t->remaining_samples -= elapsed_samples;
        return 0u;
    }
    first = t->remaining_samples - 1u;
    rem = elapsed_samples - t->remaining_samples;
    due = 1u + rem / interval_samples;
    /* Do not consume time if the caller's output buffer cannot hold every
     * event. It can retry this exact block with a larger buffer. */
    if (due > capacity) {
        t->remaining_samples = old_remaining;
        t->interval_samples = old_interval;
        return 0u;
    }
    for (i = 0u; i < due; ++i)
        event_offsets[i] = first + i * interval_samples;
    t->remaining_samples = interval_samples - rem % interval_samples;
    return (uint8_t)due;
}

/* Convert the existing millisecond MIDI-input timestamp into an offset in
 * the audio block ending at now_ms. This is necessarily millisecond-granular:
 * the MIDI queue does not retain a hardware sample counter. Old queued events
 * are clamped to offset zero rather than being placed in a later block. */
static inline uint32_t marbles_transport_timestamp_offset(
    uint32_t now_ms, uint32_t event_ms, uint32_t sample_rate,
    uint32_t block_samples)
{
    uint32_t age_ms = now_ms - event_ms; /* unsigned subtraction handles wrap */
    uint64_t age_samples;
    if (!block_samples || !sample_rate) return 0u;
    age_samples = ((uint64_t)age_ms * sample_rate + 500u) / 1000u;
    if (age_samples >= block_samples) return 0u;
    return block_samples - 1u - (uint32_t)age_samples;
}

/* Convert a 24 MHz TIMER4 event timestamp to a zero-based sample offset
 * from the beginning of an audio block. TIMER4 wraps naturally; signed
 * subtraction distinguishes a recent past event from one after block start.
 * Events captured before the block are delivered at offset zero. */
static inline uint32_t marbles_transport_ticks_to_block_offset(
    uint32_t block_start_ticks, uint32_t event_ticks,
    uint32_t ticks_per_sample, uint32_t block_samples)
{
    int32_t delta;
    uint32_t offset;
    if (!block_samples || !ticks_per_sample) return 0u;
    delta = (int32_t)(event_ticks - block_start_ticks);
    if (delta <= 0) return 0u;
    offset = (uint32_t)delta / ticks_per_sample;
    return offset < block_samples ? offset : block_samples - 1u;
}

/* Sample-positioned external clock adapter. pulse_offsets contains the
 * offsets of accepted MIDI F8 pulses in this block; one event is emitted for
 * every sixth pulse, at the position of the sixth pulse. */
static inline uint8_t marbles_transport_advance_external_timed(
    marbles_transport_t *t, const uint32_t *pulse_offsets,
    uint8_t pulse_count, uint32_t block_samples,
    uint32_t *event_offsets, uint8_t capacity)
{
    uint8_t i, written = 0u, original_phase;
    uint32_t total, due, previous = 0u;
    if (!t || !t->running || !t->external || !pulse_offsets ||
        !event_offsets || !capacity || !block_samples) return 0u;
    total = (uint32_t)t->external_phase + pulse_count;
    due = total / MARBLES_EXTERNAL_PULSES_PER_STEP;
    if (due > capacity) return 0u; /* retry without consuming any MIDI pulses */
    original_phase = t->external_phase;
    for (i = 0u; i < pulse_count; ++i) {
        if (pulse_offsets[i] >= block_samples ||
            (i && pulse_offsets[i] < previous)) {
            t->external_phase = original_phase;
            return 0u;
        }
        previous = pulse_offsets[i];
        t->external_phase++;
        if (t->external_phase >= MARBLES_EXTERNAL_PULSES_PER_STEP) {
            t->external_phase = 0u;
            event_offsets[written++] = pulse_offsets[i];
        }
    }
    return written;
}

#define MARBLES_TIMED_QUEUE_CAPACITY 64u
typedef struct {
    uint32_t age_samples[MARBLES_TIMED_QUEUE_CAPACITY];
    uint8_t head;
    uint8_t count;
    uint8_t old_count; /* FIFO prefix already overdue; advanced in O(1) per block */
    uint8_t overflow;
} marbles_timed_event_queue_t;

static inline void marbles_timed_event_queue_init(marbles_timed_event_queue_t *q)
{
    if (!q) return;
    q->head = 0u;
    q->count = 0u;
    q->old_count = 0u;
    q->overflow = 0u;
}

/* Switching clock sources invalidates any queued events from the old clock.
 * Return 1 only when the source changed, allowing the caller to restart its
 * generator at the same boundary. Re-selecting the active source is inert. */
static inline uint8_t marbles_transport_select_clock(
    marbles_transport_t *t, marbles_timed_event_queue_t *q, uint8_t external)
{
    if (!t || !q) return 0u;
    external = (uint8_t)(external != 0u);
    if (t->external == external) return 0u;
    marbles_transport_set_external(t, external);
    marbles_timed_event_queue_init(q);
    return 1u;
}

/* Disabled Marbles has no consumer for transport or timed-queue work.
 * Stop and flush only on the active-to-disabled transition; repeated disabled
 * blocks then take the constant-time no-op path. Clock selection is reconciled
 * by the caller when Marbles is enabled again. */
static inline uint8_t marbles_transport_disable(
    marbles_transport_t *t, marbles_timed_event_queue_t *q,
    uint8_t *runtime_playing)
{
    if (!t || !q || !runtime_playing) return 0u;
    if (*runtime_playing || t->running) {
        marbles_transport_stop(t);
        marbles_timed_event_queue_init(q);
        *runtime_playing = 0u;
        return 1u;
    }
    return 0u;
}

/* Validate public queue state before using its FIFO invariants. */
static inline uint8_t marbles_timed_event_queue_valid(
    const marbles_timed_event_queue_t *q)
{
    return (uint8_t)(q && q->head < MARBLES_TIMED_QUEUE_CAPACITY &&
        q->count <= MARBLES_TIMED_QUEUE_CAPACITY && q->old_count <= q->count);
}

static inline void marbles_timed_event_queue_fail_closed(
    marbles_timed_event_queue_t *q)
{
    if (!q) return;
    q->head = 0u;
    q->count = 0u;
    q->old_count = 0u;
    q->overflow = 1u;
}

/* Store an event from the just-finished block as its age at the block end.
 * offset must be a valid zero-based sample position in that block. */
static inline uint8_t marbles_timed_event_queue_push(
    marbles_timed_event_queue_t *q, uint32_t offset, uint32_t block_samples)
{
    uint8_t tail;
    if (!q || !block_samples || offset >= block_samples) return 0u;
    if (!marbles_timed_event_queue_valid(q)) {
        marbles_timed_event_queue_fail_closed(q);
        return 0u;
    }
    if (q->count >= MARBLES_TIMED_QUEUE_CAPACITY) {
        q->overflow = 1u;
        return 0u;
    }
    tail = (uint8_t)((q->head + q->count) % MARBLES_TIMED_QUEUE_CAPACITY);
    q->age_samples[tail] = block_samples - 1u - offset;
    q->count++;
    return 1u;
}

/* Insert one clock batch atomically. If it cannot fit, discard the stale
 * backlog and reject the whole batch: the caller resumes on the next clock
 * event instead of retaining a partial, phase-shifted burst. overflow stays
 * set until explicit queue initialization so diagnostics can observe it. */
static inline uint8_t marbles_timed_event_queue_push_batch(
    marbles_timed_event_queue_t *q, const uint32_t *offsets,
    uint32_t event_count, uint32_t block_samples)
{
    uint32_t i;
    if (!q || (!offsets && event_count) || !block_samples) return 0u;
    if (!marbles_timed_event_queue_valid(q)) {
        marbles_timed_event_queue_fail_closed(q);
        return 0u;
    }
    if (event_count > (uint32_t)MARBLES_TIMED_QUEUE_CAPACITY - q->count) {
        q->overflow = 1u;
        q->head = 0u;
        q->count = 0u;
        q->old_count = 0u;
        return 0u;
    }
    /* Validate and append in one pass. If any offset is malformed, clear
     * the whole queue so no partial batch or stale overdue prefix survives. */
    for (i = 0u; i < event_count; ++i) {
        uint8_t tail;
        if (offsets[i] >= block_samples ||
            (i && offsets[i] < offsets[i - 1u])) {
            q->overflow = 1u;
            q->head = 0u;
            q->count = 0u;
            q->old_count = 0u;
            return 0u;
        }
        tail = (uint8_t)((q->head + q->count) % MARBLES_TIMED_QUEUE_CAPACITY);
        q->age_samples[tail] = block_samples - 1u - offsets[i];
        q->count++;
    }
    return 1u;
}

/* Internal-clock offsets are produced by marbles_transport_advance_internal_timed:
 * that adapter guarantees every offset is in-block and monotonically ordered.
 * Keep queue metadata/capacity checks here, but avoid re-validating each
 * generated offset in the audio ISR's bounded append loop. */
static inline uint8_t marbles_timed_event_queue_push_generated_batch(
    marbles_timed_event_queue_t *q, const uint32_t *offsets,
    uint32_t event_count, uint32_t block_samples)
{
    uint32_t i;
    if (!q || (!offsets && event_count) || !block_samples) return 0u;
    if (!marbles_timed_event_queue_valid(q)) {
        marbles_timed_event_queue_fail_closed(q);
        return 0u;
    }
    if (event_count > (uint32_t)MARBLES_TIMED_QUEUE_CAPACITY - q->count) {
        q->overflow = 1u;
        q->head = 0u;
        q->count = 0u;
        q->old_count = 0u;
        return 0u;
    }
    for (i = 0u; i < event_count; ++i) {
        uint8_t tail = (uint8_t)((q->head + q->count) % MARBLES_TIMED_QUEUE_CAPACITY);
        q->age_samples[tail] = block_samples - 1u - offsets[i];
        q->count++;
    }
    return 1u;
}

/* Every item already queued before a non-empty block is overdue at its
 * end. Track that FIFO prefix instead of touching up to 64 timestamps. */
static inline void marbles_timed_event_queue_advance(
    marbles_timed_event_queue_t *q, uint32_t elapsed_samples)
{
    if (!q || !elapsed_samples) return;
    if (!marbles_timed_event_queue_valid(q)) {
        marbles_timed_event_queue_fail_closed(q);
        return;
    }
    q->old_count = q->count;
}

/* Take the oldest event for this block. Overdue backlog is delivered at
 * offset zero; events still inside the block retain their original position. */
static inline uint8_t marbles_timed_event_queue_take(
    marbles_timed_event_queue_t *q, uint32_t block_samples, uint32_t *offset)
{
    uint32_t age;
    if (!q || !block_samples || !offset) return 0u;
    if (!marbles_timed_event_queue_valid(q)) {
        marbles_timed_event_queue_fail_closed(q);
        return 0u;
    }
    if (!q->count) return 0u;
    if (q->old_count) {
        *offset = 0u;
        q->old_count--;
    } else {
        age = q->age_samples[q->head];
        *offset = age >= block_samples ? 0u : block_samples - 1u - age;
    }
    q->head = (uint8_t)((q->head + 1u) % MARBLES_TIMED_QUEUE_CAPACITY);
    q->count--;
    return 1u;
}


/* Replay the selected MIDI clock/transport lane in original FIFO order.
 * The loop is bounded by the 64-entry MIDI ring. Each clock pulse is applied
 * at its own sample offset, so Start/Continue/Stop delimit phase correctly.
 * Return flags tell the caller when the random generator must be restarted. */
#define MARBLES_TIMELINE_RESET_GENERATOR 0x01u
#define MARBLES_TIMELINE_OVERFLOW       0x02u
static inline uint8_t marbles_transport_replay_midi_timeline(
    marbles_transport_t *t, marbles_timed_event_queue_t *q,
    const ric_midi_transport_timeline_t *timeline, uint32_t block_samples)
{
    uint8_t i, flags = 0u;
    if (!t || !q || !timeline || !block_samples)
        return MARBLES_TIMELINE_OVERFLOW | MARBLES_TIMELINE_RESET_GENERATOR;
    if (!marbles_timed_event_queue_valid(q)) {
        marbles_timed_event_queue_fail_closed(q);
        marbles_transport_stop(t);
        return MARBLES_TIMELINE_OVERFLOW | MARBLES_TIMELINE_RESET_GENERATOR;
    }
    if (timeline->overflow || timeline->count > RIC_MIDI_TRANSPORT_EVENT_CAPACITY) {
        marbles_transport_stop(t);
        marbles_timed_event_queue_init(q);
        return MARBLES_TIMELINE_OVERFLOW | MARBLES_TIMELINE_RESET_GENERATOR;
    }
    for (i = 0u; i < timeline->count; ++i) {
        const ric_midi_transport_event_t *e = &timeline->events[i];
        if ((uint32_t)e->sample_offset >= block_samples ||
            e->kind > RIC_MIDI_TRANSPORT_STOP) {
            marbles_transport_stop(t);
            marbles_timed_event_queue_init(q);
            return MARBLES_TIMELINE_OVERFLOW | MARBLES_TIMELINE_RESET_GENERATOR;
        }
        if (e->kind == RIC_MIDI_TRANSPORT_CLOCK) {
            if (!t->running) continue;
            if (t->external_phase + 1u >= MARBLES_EXTERNAL_PULSES_PER_STEP) {
                uint8_t tail;
                t->external_phase = 0u;
                if (q->count >= MARBLES_TIMED_QUEUE_CAPACITY) {
                    /* Match atomic batch-overflow semantics without nesting
                     * a second one-element loop inside the MIDI timeline. */
                    q->head = 0u;
                    q->count = 0u;
                    q->old_count = 0u;
                    q->overflow = 1u;
                    marbles_transport_reset_external_phase(t);
                    flags |= MARBLES_TIMELINE_RESET_GENERATOR;
                } else {
                    tail = (uint8_t)((q->head + q->count) %
                        MARBLES_TIMED_QUEUE_CAPACITY);
                    q->age_samples[tail] = block_samples - 1u -
                        (uint32_t)e->sample_offset;
                    q->count++;
                }
            } else {
                t->external_phase++;
            }
        } else if (e->kind == RIC_MIDI_TRANSPORT_START) {
            marbles_transport_start(t);
            marbles_timed_event_queue_init(q);
            flags |= MARBLES_TIMELINE_RESET_GENERATOR;
        } else if (e->kind == RIC_MIDI_TRANSPORT_CONTINUE) {
            if (!t->running) {
                marbles_transport_start(t);
                marbles_timed_event_queue_init(q);
                flags |= MARBLES_TIMELINE_RESET_GENERATOR;
            }
        } else {
            marbles_transport_stop(t);
            marbles_timed_event_queue_init(q);
            flags |= MARBLES_TIMELINE_RESET_GENERATOR;
        }
    }
    return flags;
}

#endif
