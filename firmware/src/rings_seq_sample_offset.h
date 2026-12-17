#ifndef RINGS_SEQ_SAMPLE_OFFSET_H
#define RINGS_SEQ_SAMPLE_OFFSET_H

#include <stdint.h>

/* Map a threshold in an unwrapped internal-clock phase interval to the
 * corresponding sample offset in this block. The caller must supply phase
 * values in the same units as sample_advance. External MIDI-grid advances
 * are deliberately not accepted by this helper. */
static inline int ric_seq_internal_threshold_offset(
    uint32_t phase_start,
    uint32_t sample_advance,
    uint32_t threshold,
    uint32_t *sample_offset)
{
    uint32_t elapsed;
    if (!sample_offset || threshold < phase_start)
        return 0;
    elapsed = threshold - phase_start;
    if (elapsed > sample_advance)
        return 0;
    *sample_offset = elapsed;
    return 1;
}

/* A sequencer block may cross several monotonically increasing thresholds.
 * Convert an absolute threshold after accounting for the phase at block
 * entry. This helper does not decide step/nudge/ratchet semantics. */
static inline int ric_seq_internal_elapsed_offset(
    uint32_t phase_before_block,
    uint32_t phase_after_block,
    uint32_t threshold,
    uint32_t *sample_offset)
{
    if (phase_after_block < phase_before_block)
        return 0;
    return ric_seq_internal_threshold_offset(
        phase_before_block, phase_after_block - phase_before_block,
        threshold, sample_offset);
}


/* Map a threshold inside one step-local segment to the audio block. phase_after
 * is exclusive: a threshold exactly at the segment end belongs to the next
 * segment/block and is deliberately deferred. block_elapsed is the number of
 * audio samples already consumed by earlier step segments in this block.
 * A threshold already behind phase_before is due at this segment's start. */
static inline int ric_seq_internal_segment_offset(
    uint32_t phase_before,
    uint32_t phase_after,
    uint32_t threshold,
    uint32_t block_elapsed,
    uint32_t block_samples,
    uint32_t *sample_offset)
{
    uint32_t relative, absolute;
    if (!sample_offset || !block_samples || block_samples > 65535u ||
        block_elapsed >= block_samples || phase_after < phase_before)
        return 0;
    if (threshold <= phase_before) {
        relative = 0u;
    } else {
        relative = threshold - phase_before;
        if (relative >= phase_after - phase_before)
            return 0;
    }
    if (relative > UINT32_MAX - block_elapsed)
        return 0;
    absolute = block_elapsed + relative;
    if (absolute >= block_samples)
        return 0;
    *sample_offset = absolute;
    return 1;
}



/* A latched NUDGE/TIME event is due at its own threshold, but never later
 * than the current step boundary (the existing seq_nd_due rule). The
 * boundary can be included when more block samples remain; an event exactly
 * at the audio block end is deferred by segment_offset's exclusive end. */
static inline int ric_seq_internal_due_offset(
    uint32_t phase_before,
    uint32_t phase_after,
    uint32_t due_threshold,
    uint32_t step_end,
    uint32_t block_elapsed,
    uint32_t block_samples,
    uint32_t *sample_offset)
{
    uint32_t due_at = due_threshold < step_end ? due_threshold : step_end;
    uint32_t relative, absolute;
    if (!sample_offset || !block_samples || block_samples > 65535u ||
        block_elapsed >= block_samples || phase_after < phase_before)
        return 0;
    if (due_at < phase_before) {
        relative = 0u;
    } else if (due_at < phase_after) {
        relative = due_at - phase_before;
    } else if (due_at == step_end && due_at == phase_after) {
        /* seq_nd_due runs before the boundary transition. Include the
         * boundary sample when this segment ends at the step boundary and
         * the audio block still has samples remaining. */
        relative = phase_after - phase_before;
    } else {
        return 0;
    }
    if (relative > UINT32_MAX - block_elapsed)
        return 0;
    absolute = block_elapsed + relative;
    if (absolute >= block_samples)
        return 0;
    *sample_offset = absolute;
    return 1;
}

/* Gate countdown uses the same exclusive block-end rule: a gate expiring
 * exactly after the final sample is released at offset zero next block. */
static inline int ric_seq_internal_gate_release_offset(
    uint32_t gate_remaining,
    uint32_t block_samples,
    uint32_t *sample_offset,
    uint32_t *remaining_after)
{
    if (!block_samples || block_samples > 65535u || !remaining_after)
        return 0;
    if (gate_remaining < block_samples) {
        if (!sample_offset) return 0;
        *sample_offset = gate_remaining;
        *remaining_after = 0u;
        return 1;
    }
    *remaining_after = gate_remaining - block_samples;
    return 0;
}


/* Schedule a gate relative to a note-on that occurs inside this block.
 * A gate expiring exactly at block_samples is carried as zero remaining and
 * released at offset zero of the next block. This is intentionally separate
 * from gate_release_offset(), whose countdown begins at block entry. */
static inline int ric_seq_internal_gate_after_onset(
    uint32_t onset_offset,
    uint32_t gate_samples,
    uint32_t block_samples,
    uint32_t *sample_offset,
    uint32_t *remaining_after)
{
    uint32_t expiry;
    if (!block_samples || block_samples > 65535u ||
        onset_offset >= block_samples || !remaining_after ||
        gate_samples > UINT32_MAX - onset_offset)
        return 0;
    expiry = onset_offset + gate_samples;
    if (expiry < block_samples) {
        if (!sample_offset) return 0;
        *sample_offset = expiry;
        *remaining_after = 0u;
        return 1;
    }
    *remaining_after = expiry - block_samples;
    return 0;
}

#endif
