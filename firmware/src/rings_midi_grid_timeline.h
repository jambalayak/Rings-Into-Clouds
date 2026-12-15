#ifndef RINGS_MIDI_GRID_TIMELINE_H
#define RINGS_MIDI_GRID_TIMELINE_H

#include <stdint.h>

#define RIC_MIDI_CLOCK_GRID 24000u

/* Convert one ordered section of external-clock phase to sample time. Carry
 * the same fractional numerator across sections so splitting a constant-
 * tempo block cannot change the aggregate result. A nonzero div_denominator
 * applies the firmware's existing quarter-period quantisation. */
static inline uint32_t ric_midi_grid_advance_segment(
    uint32_t *remainder, uint32_t grid_units,
    uint32_t quarter_samples, uint32_t div_denominator)
{
    uint32_t numerator, samples;
    if (!remainder) return 0u;
    if (div_denominator)
        quarter_samples = (quarter_samples / div_denominator) * div_denominator;
    /* Firmware bounds grid_units to at most GRID/2 and quarter_samples to
     * 66150, so the original 32-bit numerator remains sufficient. */
    numerator = grid_units * quarter_samples + *remainder;
    samples = numerator / RIC_MIDI_CLOCK_GRID;
    *remainder = numerator % RIC_MIDI_CLOCK_GRID;
    return samples;
}

/* Rescale an in-step phase and its fractional grid carry at a tempo boundary.
 * Rounding is intentionally identical to midi_clock_scale_phase(). */
static inline uint32_t ric_midi_grid_scale_phase(
    uint32_t value, uint32_t new_period, uint32_t old_period,
    uint32_t *remainder)
{
    uint64_t phase;
    if (!remainder || !old_period) return value;
    phase = (uint64_t)value * RIC_MIDI_CLOCK_GRID + *remainder;
    phase = (phase * new_period + old_period / 2u) / old_period;
    *remainder = (uint32_t)(phase % RIC_MIDI_CLOCK_GRID);
    return (uint32_t)(phase / RIC_MIDI_CLOCK_GRID);
}

#endif
