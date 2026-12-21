/* SPDX-License-Identifier: GPL-3.0-only
 * Sample-domain external MIDI clock phase accumulator.
 * Timer deltas are unsigned so TIMER4 wrap is naturally supported. */
#ifndef RIC_MIDI_CLOCK_SAMPLE_PHASE_H
#define RIC_MIDI_CLOCK_SAMPLE_PHASE_H
#include <stdint.h>

typedef struct {
    uint32_t pos;
    uint32_t rendered;
    uint32_t last_pulse_ticks;
    uint32_t interval_ticks;
    uint32_t pulse_units;
    uint8_t have_pulse;
} ric_midi_clock_sample_phase_t;

static inline void ric_midi_clock_sample_phase_init(
    ric_midi_clock_sample_phase_t *s, uint32_t pulse_units,
    uint32_t nominal_interval_ticks)
{
    if (!s) return;
    s->pos = 0u;
    s->rendered = 0u;
    s->last_pulse_ticks = 0u;
    s->interval_ticks = nominal_interval_ticks;
    s->pulse_units = pulse_units;
    s->have_pulse = 0u;
}

static inline void ric_midi_clock_sample_phase_reset(
    ric_midi_clock_sample_phase_t *s, uint32_t pulse_units,
    uint32_t nominal_interval_ticks)
{
    ric_midi_clock_sample_phase_init(s, pulse_units, nominal_interval_ticks);
}

/* MIDI Start resets musical phase to step zero. */
static inline void ric_midi_clock_sample_phase_start(
    ric_midi_clock_sample_phase_t *s, uint32_t pulse_units,
    uint32_t nominal_interval_ticks)
{
    ric_midi_clock_sample_phase_reset(s, pulse_units, nominal_interval_ticks);
}

/* MIDI Continue preserves the rendered musical position but discards the
 * old pulse interval so interpolation restarts from the next clock pulse. */
static inline void ric_midi_clock_sample_phase_continue(
    ric_midi_clock_sample_phase_t *s, uint32_t pulse_units,
    uint32_t nominal_interval_ticks)
{
    if (!s) return;
    s->pos = s->rendered;
    s->last_pulse_ticks = 0u;
    s->interval_ticks = nominal_interval_ticks;
    s->pulse_units = pulse_units;
    s->have_pulse = 0u;
}

/* Advance to a hardware timer timestamp. Interpolation is the exact rational
 * fraction of the pulse interval, not a truncated Q8 millisecond rate.
 * Keep one phase unit in reserve until the next pulse actually arrives. */
static inline uint32_t ric_midi_clock_sample_phase_advance(
    ric_midi_clock_sample_phase_t *s, uint32_t now_ticks)
{
    uint32_t elapsed, offset, target, delta;
    if (!s || !s->have_pulse || !s->interval_ticks || !s->pulse_units)
        return 0u;
    elapsed = now_ticks - s->last_pulse_ticks;
    /* A timestamp from before the pulse is stale, not a timer-wrap delta.
     * Valid wraparound deltas remain below half the uint32_t range. */
    if (elapsed >= 0x80000000u) return 0u;
    if (elapsed > s->interval_ticks) elapsed = s->interval_ticks;
    offset = (uint32_t)(((uint64_t)elapsed * s->pulse_units) /
                        s->interval_ticks);
    if (offset >= s->pulse_units) offset = s->pulse_units - 1u;
    target = s->pos + offset;
    delta = target - s->rendered;
    if ((int32_t)delta < 0) delta = 0u;
    s->rendered += delta;
    return delta;
}

/* Call after advancing to this pulse's exact timer timestamp. A valid
 * forward pulse always advances musical phase. Only intervals inside the
 * caller's legacy acceptance window replace the interpolation interval. */
static inline void ric_midi_clock_sample_phase_pulse_filtered(
    ric_midi_clock_sample_phase_t *s, uint32_t pulse_ticks,
    uint32_t min_interval_ticks, uint32_t max_interval_ticks)
{
    uint32_t interval;
    if (!s) return;
    if (s->have_pulse) {
        interval = pulse_ticks - s->last_pulse_ticks;
        /* A duplicate or out-of-order timestamp must not move the phase
         * origin backwards. Unsigned subtraction still accepts timer wrap;
         * valid forward intervals are strictly less than half the range. */
        if (interval >= 0x80000000u)
            return;
        /* Multiple valid pulses can share one timer tick (or one legacy
         * millisecond). Count each pulse, but keep the last distinct origin
         * and the prior interval until time advances again. */
        if (!interval) {
            s->pos += s->pulse_units;
            return;
        }
        if (interval >= min_interval_ticks && interval <= max_interval_ticks)
            s->interval_ticks = interval;
        s->pos += s->pulse_units;
    }
    s->last_pulse_ticks = pulse_ticks;
    s->have_pulse = 1u;
}

/* Unfiltered convenience form for standalone phase tests and adapters. */
static inline void ric_midi_clock_sample_phase_pulse(
    ric_midi_clock_sample_phase_t *s, uint32_t pulse_ticks)
{
    ric_midi_clock_sample_phase_pulse_filtered(s, pulse_ticks, 1u, 0x7FFFFFFFu);
}

#endif
