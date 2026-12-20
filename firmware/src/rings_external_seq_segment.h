#ifndef RIC_RINGS_EXTERNAL_SEQ_SEGMENT_H
#define RIC_RINGS_EXTERNAL_SEQ_SEGMENT_H

#include <stdint.h>
#include "rings_midi_grid_timeline.h"

/* One chronologically bounded MIDI-clock segment inside an audio block.
 * Keep the grid accumulator state and real audio coordinates together: the
 * sequencer's phase is converted from grid units, but its events are consumed
 * at absolute block-sample offsets. */
typedef struct {
    uint32_t remainder_before;
    uint32_t grid_units;
    uint32_t quarter_samples;
    uint32_t div_denominator;
    uint32_t sample_begin;
    uint32_t sample_end;
    uint32_t block_samples;
    uint8_t include_segment_end;
} ric_rings_external_seq_segment_t;

static inline int ric_rings_external_seq_segment_valid(
    const ric_rings_external_seq_segment_t *segment)
{
    return segment &&
        segment->remainder_before < RIC_MIDI_CLOCK_GRID &&
        segment->quarter_samples != 0u &&
        segment->block_samples != 0u &&
        segment->block_samples <= 65535u &&
        segment->sample_begin < segment->block_samples &&
        segment->sample_end >= segment->sample_begin &&
        segment->sample_end <= segment->block_samples &&
        (!segment->include_segment_end ||
         segment->sample_end < segment->block_samples);
}

/* Map a converted sequencer-phase threshold to the first real audio sample
 * at/after it. The result is absolute within the audio block, not relative to
 * this MIDI segment. A final segment is exclusive at its end; an intermediate
 * segment may include its end so the next tempo segment starts after it. */
static inline int ric_rings_external_seq_segment_offset(
    const ric_rings_external_seq_segment_t *segment,
    uint32_t sample_threshold, uint32_t *sample_offset)
{
    if (!ric_rings_external_seq_segment_valid(segment))
        return 0;
    return ric_midi_grid_sample_threshold_offset(
        segment->remainder_before, segment->grid_units,
        segment->quarter_samples, segment->div_denominator,
        sample_threshold, segment->sample_begin, segment->sample_end,
        segment->block_samples, segment->include_segment_end,
        sample_offset);
}

/* Advance this track's phase once and return the carry for the next segment.
 * Callers snapshot remainder_before before this operation; do not advance the
 * production accumulator separately and then call this helper as well. */
static inline int ric_rings_external_seq_segment_advance(
    const ric_rings_external_seq_segment_t *segment,
    uint32_t *remainder_after, uint32_t *phase_advance)
{
    uint32_t remainder, phase;
    if (!ric_rings_external_seq_segment_valid(segment) ||
        !remainder_after || !phase_advance)
        return 0;
    remainder = segment->remainder_before;
    phase = ric_midi_grid_advance_segment(&remainder, segment->grid_units,
        segment->quarter_samples, segment->div_denominator);
    *remainder_after = remainder;
    *phase_advance = phase;
    return 1;
}

/* Map a phase threshold expressed in the caller's sequencer phase coordinates
 * (rather than segment-relative coordinates). Already-due thresholds land at
 * the segment origin; a threshold beyond the segment is rejected. */
static inline int ric_rings_external_seq_event_offset(
    const ric_rings_external_seq_segment_t *segment,
    uint32_t phase_before, uint32_t phase_threshold,
    uint32_t *sample_offset)
{
    if (!ric_rings_external_seq_segment_valid(segment))
        return 0;
    if (phase_threshold <= phase_before) {
        if (!sample_offset)
            return 0;
        *sample_offset = segment->sample_begin;
        return 1;
    }
    return ric_rings_external_seq_segment_offset(segment,
        phase_threshold - phase_before, sample_offset);
}

/* Return the greatest converted phase threshold whose first sample is
 * at or before sample_offset. This is the inverse needed when a real-sample
 * gate release wins the race against the next phase event. It uses the same
 * integer threshold mapper as forward event placement, so coincident phase
 * thresholds remain due together. */
static inline int ric_rings_external_seq_phase_at_sample(
    const ric_rings_external_seq_segment_t *segment,
    uint32_t phase_before, uint32_t phase_advance,
    uint32_t sample_offset, uint32_t *phase_at_sample)
{
    uint32_t lo = 0u, hi = phase_advance;
    if (!phase_at_sample ||
        phase_advance > UINT32_MAX - phase_before ||
        !ric_rings_external_seq_segment_valid(segment) ||
        sample_offset < segment->sample_begin ||
        sample_offset > segment->sample_end ||
        (sample_offset == segment->sample_end &&
         !segment->include_segment_end))
        return 0;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo + 1u) / 2u;
        uint32_t mapped;
        if (ric_rings_external_seq_event_offset(segment, phase_before,
                phase_before + mid, &mapped) && mapped <= sample_offset)
            lo = mid;
        else
            hi = mid - 1u;
    }
    *phase_at_sample = phase_before + lo;
    return 1;
}

/* Advance a real-sample gate through one external-clock segment. A gate
 * expiring exactly at the exclusive segment end is carried as zero and
 * released at the next segment's origin. On release, sample_offset is
 * absolute within the audio block. */
static inline int ric_rings_external_seq_gate_advance(
    uint32_t *gate_remaining, uint32_t segment_samples,
    uint32_t segment_begin, uint32_t *sample_offset)
{
    if (!gate_remaining || !sample_offset)
        return 0;
    if (*gate_remaining == 0u) {
        *sample_offset = segment_begin;
        return 1;
    }
    if (*gate_remaining < segment_samples) {
        *sample_offset = segment_begin + *gate_remaining;
        *gate_remaining = 0u;
        return 1;
    }
    if (*gate_remaining == segment_samples) {
        *gate_remaining = 0u;
        return 0;
    }
    *gate_remaining -= segment_samples;
    return 0;
}

#endif
