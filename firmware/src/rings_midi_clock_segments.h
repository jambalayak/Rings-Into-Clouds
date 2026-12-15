/* SPDX-License-Identifier: GPL-3.0-only
 * Host-testable external MIDI clock segmentation.
 * TIMER4 timestamps are 24 MHz; audio samples are 544 TIMER4 ticks apart
 * on the FM-1 audio path. This helper is deliberately not wired into audio. */
#ifndef RIC_MIDI_CLOCK_SEGMENTS_H
#define RIC_MIDI_CLOCK_SEGMENTS_H

#include <stdint.h>

#define RIC_MIDI_CLOCK_TIMER_HZ 24000000u
#define RIC_MIDI_CLOCK_TICKS_PER_SAMPLE 544u
#define RIC_MIDI_CLOCK_PPQN 24u
#define RIC_MIDI_CLOCK_TEMPO_PULSES 6u
#define RIC_MIDI_CLOCK_MIN_SIX_PULSE_TICKS 1488000u
#define RIC_MIDI_CLOCK_MAX_SIX_PULSE_TICKS 9000000u

typedef struct {
    uint32_t sample_offset;
    uint32_t quarter_samples;
} ric_midi_clock_segment_t;

typedef struct {
    uint32_t sample_rate;
    uint32_t quarter_samples;
    uint32_t anchor_ticks;
    uint32_t last_ticks;
    uint32_t phase_units; /* one quarter note = 24000 units */
    uint8_t running;
    uint8_t have_pulse;
    uint8_t tempo_pulses;
} ric_midi_clock_segments_t;

static inline void ric_midi_clock_segments_init(
    ric_midi_clock_segments_t *clock, uint32_t sample_rate,
    uint32_t initial_quarter_samples)
{
    if (!clock) return;
    clock->sample_rate = sample_rate;
    clock->quarter_samples = initial_quarter_samples;
    clock->anchor_ticks = 0u;
    clock->last_ticks = 0u;
    clock->phase_units = 0u;
    clock->running = 0u;
    clock->have_pulse = 0u;
    clock->tempo_pulses = 0u;
}

static inline void ric_midi_clock_segments_start(ric_midi_clock_segments_t *clock)
{
    if (!clock) return;
    clock->running = 1u;
    clock->have_pulse = 0u;
    clock->tempo_pulses = 0u;
    clock->phase_units = 0u;
}

static inline void ric_midi_clock_segments_continue(ric_midi_clock_segments_t *clock)
{
    if (!clock) return;
    clock->running = 1u;
    clock->have_pulse = 0u;
    clock->tempo_pulses = 0u;
}

static inline void ric_midi_clock_segments_stop(ric_midi_clock_segments_t *clock)
{
    if (!clock) return;
    clock->running = 0u;
    clock->have_pulse = 0u;
    clock->tempo_pulses = 0u;
}

static inline void ric_midi_clock_segments_lost(ric_midi_clock_segments_t *clock)
{
    ric_midi_clock_segments_stop(clock);
}

/* Map a TIMER4 timestamp to the current audio block. Signed subtraction makes
 * the comparison safe across the 32-bit timer wrap for nearby events. */
static inline uint32_t ric_midi_clock_ticks_to_sample_offset(
    uint32_t block_start_ticks, uint32_t event_ticks, uint32_t block_samples)
{
    int32_t delta;
    uint32_t offset;
    if (!block_samples) return 0u;
    delta = (int32_t)(event_ticks - block_start_ticks);
    if (delta <= 0) return 0u;
    offset = (uint32_t)delta / RIC_MIDI_CLOCK_TICKS_PER_SAMPLE;
    /* block_samples is an out-of-range sentinel; never pull a future pulse
     * backwards onto the final sample of this block. */
    return offset < block_samples ? offset : block_samples;
}

/* One pulse updates the six-pulse tempo estimator. Six F8 intervals span a
 * quarter-note/4, so quarter_samples = sample_rate * elapsed_ticks * 4 / 24M.
 * Tempo changes are reported at this pulse's own sample offset. */
static inline uint8_t ric_midi_clock_segments_pulse(
    ric_midi_clock_segments_t *clock, uint32_t pulse_ticks,
    uint32_t block_start_ticks, uint32_t block_samples,
    uint32_t *sample_offset, uint8_t *tempo_changed)
{
    uint32_t elapsed;
    if (!clock || !clock->running || !clock->sample_rate ||
        !block_samples || !sample_offset || !tempo_changed)
        return 0u;
    *sample_offset = ric_midi_clock_ticks_to_sample_offset(
        block_start_ticks, pulse_ticks, block_samples);
    if (*sample_offset >= block_samples) return 0u;
    *tempo_changed = 0u;
    if (!clock->have_pulse) {
        clock->anchor_ticks = pulse_ticks;
        clock->last_ticks = pulse_ticks;
        clock->tempo_pulses = 0u;
        clock->have_pulse = 1u;
        clock->phase_units += 1000u;
        return 1u;
    }
    if ((int32_t)(pulse_ticks - clock->last_ticks) < 0)
        return 0u;
    clock->last_ticks = pulse_ticks;
    clock->phase_units += 1000u;
    if (++clock->tempo_pulses == RIC_MIDI_CLOCK_TEMPO_PULSES) {
        elapsed = pulse_ticks - clock->anchor_ticks;
        clock->anchor_ticks = pulse_ticks;
        clock->tempo_pulses = 0u;
        if (elapsed >= RIC_MIDI_CLOCK_MIN_SIX_PULSE_TICKS &&
            elapsed <= RIC_MIDI_CLOCK_MAX_SIX_PULSE_TICKS) {
            uint64_t numerator = (uint64_t)clock->sample_rate * elapsed * 4u;
            uint32_t next = (uint32_t)((numerator + RIC_MIDI_CLOCK_TIMER_HZ / 2u) /
                                       RIC_MIDI_CLOCK_TIMER_HZ);
            if (next && next != clock->quarter_samples) {
                clock->quarter_samples = next;
                *tempo_changed = 1u;
            }
        }
    }
    return 1u;
}

/* Process a chronological pulse batch atomically. The first segment always
 * starts at sample zero; each tempo change adds/replaces a segment at the
 * sixth pulse's exact offset. Same-sample changes collapse to the last value. */
static inline uint8_t ric_midi_clock_segments_process_block(
    ric_midi_clock_segments_t *clock, uint32_t block_start_ticks,
    const uint32_t *pulse_ticks, uint8_t pulse_count, uint32_t block_samples,
    ric_midi_clock_segment_t *segments, uint8_t capacity)
{
    ric_midi_clock_segments_t next;
    uint8_t count = 1u, i;
    uint32_t offset, previous = 0u;
    if (!clock || !clock->running || !block_samples || !segments ||
        !capacity || (pulse_count && !pulse_ticks) ||
        (uint16_t)pulse_count + 1u > capacity)
        return 0u;
    for (i = 1u; i < pulse_count; ++i)
        if ((int32_t)(pulse_ticks[i] - pulse_ticks[i - 1u]) < 0)
            return 0u;
    next = *clock;
    segments[0].sample_offset = 0u;
    segments[0].quarter_samples = next.quarter_samples;
    for (i = 0u; i < pulse_count; ++i) {
        uint8_t changed;
        if (!ric_midi_clock_segments_pulse(&next, pulse_ticks[i],
                block_start_ticks, block_samples, &offset, &changed))
            return 0u;
        if (i && offset < previous) return 0u;
        previous = offset;
        if (changed) {
            if (segments[count - 1u].sample_offset == offset) {
                segments[count - 1u].quarter_samples = next.quarter_samples;
            } else {
                segments[count].sample_offset = offset;
                segments[count].quarter_samples = next.quarter_samples;
                ++count;
            }
        }
    }
    *clock = next;
    return count;
}

#endif
