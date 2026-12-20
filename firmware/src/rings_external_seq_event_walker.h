/* SPDX-License-Identifier: GPL-3.0-only
 * Build a sample-ordered event batch for one external MIDI-clock segment.
 */
#ifndef RIC_RINGS_EXTERNAL_SEQ_EVENT_WALKER_H
#define RIC_RINGS_EXTERNAL_SEQ_EVENT_WALKER_H

#include <stdint.h>
#include "rings_external_seq_segment.h"
#include "rings_seq_segment_walker.h"

typedef struct {
    uint32_t phase_threshold;
    uint8_t kind;
    uint8_t step_index;
    uint8_t ordinal;
} ric_rings_external_seq_candidate_t;

/*
 * Convert already-latched sequencer phase thresholds to absolute block
 * samples, combine them with a real-sample gate deadline, and order the
 * result chronologically. Candidate order is retained for coincident
 * non-gate events; gate release is always first at a shared sample.
 *
 * Thresholds at the segment's exclusive end are left for the next segment.
 * An intermediate segment may include its end, as controlled by segment.
 * The gate countdown is advanced in real samples and exact-end expiry is
 * carried as zero for release at the next segment origin.
 *
 * This is deliberately a planner: it does not read patterns, roll chance,
 * mutate sequencer state, or dispatch notes.
 */
static inline int ric_rings_external_seq_walk_segment(
    const ric_rings_external_seq_segment_t *segment,
    uint32_t phase_before,
    const ric_rings_external_seq_candidate_t *candidates,
    uint32_t candidate_count,
    uint32_t *gate_remaining,
    uint8_t gate_step_index,
    ric_seq_walk_result_t *out)
{
    uint32_t i, next_gate;
    ric_seq_walk_result_t planned;
    uint32_t gate_offset;

    if (!out)
        return 0;
    ric_seq_walk_clear(out);
    if (!ric_rings_external_seq_segment_valid(segment) ||
        (!candidates && candidate_count) ||
        candidate_count > RIC_SEQ_WALK_MAX_EVENTS ||
        !gate_remaining ||
        segment->grid_units > UINT32_MAX - phase_before)
        return 0;

    next_gate = *gate_remaining;
    if (ric_rings_external_seq_gate_advance(&next_gate,
            segment->sample_end - segment->sample_begin,
            segment->sample_begin, &gate_offset)) {
        if (!ric_seq_walk_push(&planned, gate_offset,
                segment->block_samples, RIC_SEQ_WALK_GATE_RELEASE,
                gate_step_index, 0u))
            goto invalid;
    } else {
        ric_seq_walk_clear(&planned);
    }

    for (i = 0u; i < candidate_count; ++i) {
        uint32_t offset;
        if (candidates[i].kind == RIC_SEQ_WALK_GATE_RELEASE ||
            candidates[i].kind > RIC_SEQ_WALK_RATCHET)
            goto invalid;
        if (!ric_rings_external_seq_event_offset(segment, phase_before,
                candidates[i].phase_threshold, &offset))
            continue; /* not reached in this segment, or exclusive end */
        if (!ric_seq_walk_push(&planned, offset, segment->block_samples,
                candidates[i].kind, candidates[i].step_index,
                candidates[i].ordinal))
            goto invalid;
    }

    *out = planned;
    *gate_remaining = next_gate;
    return 1;

invalid:
    ric_seq_walk_clear(out);
    out->overflow = 1u;
    return 0;
}

#endif
