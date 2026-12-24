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


/* Map a sample-domain phase threshold inside one monotonic external-clock
 * segment to its first sample offset. Keep the grid remainder in the phase
 * coordinates: dropping it can move a boundary by one sample. Internal
 * tempo-boundary segments include their end sample; the final block segment
 * is end-exclusive. */
static inline int ric_midi_grid_threshold_sample_offset(
    uint32_t phase_before, uint32_t remainder_before,
    uint32_t phase_after, uint32_t remainder_after, uint32_t threshold,
    uint32_t sample_before, uint32_t sample_after, uint32_t block_samples,
    uint8_t include_segment_end, uint32_t *sample_offset)
{
    uint64_t before, after, due, span, product;
    uint32_t sample_span, relative;
    if (!sample_offset || !block_samples || block_samples > 65535u ||
        sample_before >= block_samples || sample_after > block_samples ||
        sample_after < sample_before || remainder_before >= RIC_MIDI_CLOCK_GRID ||
        remainder_after >= RIC_MIDI_CLOCK_GRID ||
        (include_segment_end && sample_after >= block_samples))
        return 0;
    before = (uint64_t)phase_before * RIC_MIDI_CLOCK_GRID + remainder_before;
    after = (uint64_t)phase_after * RIC_MIDI_CLOCK_GRID + remainder_after;
    due = (uint64_t)threshold * RIC_MIDI_CLOCK_GRID;
    if (after < before || due > after)
        return 0;
    if (due <= before) {
        relative = 0u;
    } else {
        if (due == after && !include_segment_end)
            return 0;
        span = after - before;
        sample_span = sample_after - sample_before;
        if (!span) return 0;
        product = (due - before) * sample_span;
        relative = (uint32_t)(product / span + (product % span != 0u));
    }
    if (relative > sample_after - sample_before ||
        sample_before + relative >= block_samples)
        return 0;
    *sample_offset = sample_before + relative;
    return 1;
}


/* Map a threshold in the converted sample-phase of one external-clock
 * segment back to the first audio sample at or after that crossing. This
 * inverse is needed by sequencer/ARP producers: their phase advances in
 * converted samples, while the transport segment is positioned in MIDI-grid
 * units. Binary search uses the exact same integer conversion and carry as
 * ric_midi_grid_advance_segment, then the grid threshold mapper performs the
 * sample interpolation. */
static inline int ric_midi_grid_sample_threshold_offset(
    uint32_t remainder_before, uint32_t grid_units,
    uint32_t quarter_samples, uint32_t div_denominator,
    uint32_t sample_threshold, uint32_t sample_before,
    uint32_t sample_after, uint32_t block_samples,
    uint8_t include_segment_end, uint32_t *sample_offset)
{
    uint32_t lo = 0u, hi = grid_units, remainder_after, phase_after;
    if (!sample_offset || remainder_before >= RIC_MIDI_CLOCK_GRID ||
        !block_samples || block_samples > 65535u ||
        sample_before >= block_samples || sample_after > block_samples ||
        sample_after < sample_before ||
        (include_segment_end && sample_after >= block_samples))
        return 0;
    if (div_denominator)
        quarter_samples = (quarter_samples / div_denominator) * div_denominator;
    remainder_after = remainder_before;
    phase_after = ric_midi_grid_advance_segment(
        &remainder_after, grid_units, quarter_samples, 0u);
    if (sample_threshold > phase_after)
        return 0;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        uint32_t rem = remainder_before;
        uint32_t phase = ric_midi_grid_advance_segment(&rem, mid, quarter_samples, 0u);
        if (phase >= sample_threshold)
            hi = mid;
        else
            lo = mid + 1u;
    }
    /* The binary search can legitimately resolve a threshold at the exact
     * end of the converted segment. Defer it when this is an end-exclusive
     * segment, even if fractional carry makes the grid-coordinate mapper
     * appear fractionally before its endpoint. */
    if (sample_threshold != 0u && lo == grid_units && !include_segment_end)
        return 0;
    return ric_midi_grid_threshold_sample_offset(
        0u, remainder_before, grid_units, remainder_after, lo,
        sample_before, sample_after, block_samples, include_segment_end,
        sample_offset);
}


/* Immutable snapshot of one external-clock segment for a track. Capture the
 * incoming remainder before advancing the track; event thresholds are in the
 * converted phase domain, while sample_before/sample_after are physical block
 * positions. Keeping both prevents seq_tick from confusing grid units with
 * audio samples when it later stages note transitions. */
typedef struct {
    uint32_t remainder_before;
    uint32_t grid_units;
    uint32_t quarter_samples;
    uint32_t div_denominator;
    uint32_t phase_advance;
    uint32_t remainder_after;
    uint32_t sample_before;
    uint32_t sample_after;
    uint32_t block_samples;
    uint8_t include_segment_end;
} ric_midi_grid_segment_t;

static inline int ric_midi_grid_segment_capture(
    ric_midi_grid_segment_t *segment, uint32_t *remainder,
    uint32_t grid_units, uint32_t quarter_samples,
    uint32_t div_denominator, uint32_t sample_before,
    uint32_t sample_after, uint32_t block_samples,
    uint8_t include_segment_end)
{
    uint32_t before, after, advance;
    if (!segment || !remainder || *remainder >= RIC_MIDI_CLOCK_GRID ||
        !block_samples || block_samples > 65535u ||
        sample_before >= block_samples || sample_after > block_samples ||
        sample_after < sample_before ||
        (include_segment_end && sample_after >= block_samples))
        return 0;
    before = *remainder;
    after = before;
    advance = ric_midi_grid_advance_segment(
        &after, grid_units, quarter_samples, div_denominator);
    segment->remainder_before = before;
    segment->grid_units = grid_units;
    segment->quarter_samples = quarter_samples;
    segment->div_denominator = div_denominator;
    segment->phase_advance = advance;
    segment->remainder_after = after;
    segment->sample_before = sample_before;
    segment->sample_after = sample_after;
    segment->block_samples = block_samples;
    segment->include_segment_end = include_segment_end;
    *remainder = after;
    return 1;
}

/* Resolve a converted sequencer-phase threshold through the exact segment
 * conversion and carry. A false result means the threshold is outside this
 * segment (including an end-exclusive block boundary). */
static inline int ric_midi_grid_segment_threshold_offset(
    const ric_midi_grid_segment_t *segment, uint32_t threshold,
    uint32_t *sample_offset)
{
    if (!segment) return 0;
    return ric_midi_grid_sample_threshold_offset(
        segment->remainder_before, segment->grid_units,
        segment->quarter_samples, segment->div_denominator, threshold,
        segment->sample_before, segment->sample_after,
        segment->block_samples, segment->include_segment_end, sample_offset);
}

#endif
