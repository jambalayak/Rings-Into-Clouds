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

#endif
