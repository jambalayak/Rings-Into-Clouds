/* SPDX-License-Identifier: GPL-3.0-only
 * Map external sequencer phase thresholds onto their real audio-block samples.
 */
#ifndef RIC_RINGS_EXTERNAL_SEQ_OFFSET_H
#define RIC_RINGS_EXTERNAL_SEQ_OFFSET_H

#include <stdint.h>

/*
 * External MIDI-clock replay is processed in chronological segments. The
 * sequencer phase advances by phase_advance grid units while sample_advance
 * real audio samples elapse, beginning at sample_origin in the audio block.
 *
 * A threshold at/behind phase_start is due at the segment origin. A threshold
 * at phase_after is exclusive and belongs to the next segment. For an
 * interior threshold, ceil() maps the crossing to the first real sample at
 * which the interpolated phase has reached it. All outputs are committed
 * only after validation.
 */
static inline int ric_external_seq_threshold_offset(
    uint32_t phase_start,
    uint32_t phase_advance,
    uint32_t threshold,
    uint32_t sample_origin,
    uint32_t sample_advance,
    uint32_t block_samples,
    uint32_t *sample_offset)
{
    uint32_t phase_after, relative, sample_delta;
    uint64_t scaled;
    if (!sample_offset || !block_samples || block_samples > 65535u ||
        sample_origin >= block_samples ||
        sample_advance > block_samples - sample_origin ||
        phase_advance > UINT32_MAX - phase_start)
        return 0;
    phase_after = phase_start + phase_advance;
    if (threshold <= phase_start) {
        *sample_offset = sample_origin;
        return 1;
    }
    if (!phase_advance || threshold >= phase_after)
        return 0;
    relative = threshold - phase_start;
    scaled = (uint64_t)relative * sample_advance;
    sample_delta = (uint32_t)((scaled + phase_advance - 1u) / phase_advance);
    if (sample_delta >= sample_advance)
        return 0;
    *sample_offset = sample_origin + sample_delta;
    return 1;
}

#endif
