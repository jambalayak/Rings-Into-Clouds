/* SPDX-License-Identifier: GPL-3.0-only
 * Bounded ARP phase-crossing to physical sample timeline adapter.
 */
#ifndef RIC_RINGS_ARP_EVENT_TIMELINE_H
#define RIC_RINGS_ARP_EVENT_TIMELINE_H

#include <stdint.h>
#include "rings_midi_grid_timeline.h"

#define RIC_ARP_TIMELINE_MAX_CROSSINGS 8u

typedef struct {
    uint32_t phase_threshold;
    uint32_t sample_offset;
    uint32_t step_index;
} ric_arp_timeline_crossing_t;

/* Convert the phase interval consumed by arp_step into ordered step crossings.
 * Internal clock phase is sample phase and maps directly. External clock phase
 * must be resolved through the immutable grid segment so fractional carry and
 * physical MIDI-clock pulse positions are preserved. Outputs are committed
 * only when the complete bounded timeline is valid. */
static inline int ric_arp_timeline_collect_with_index_advance(
    uint32_t phase_before, uint32_t phase_advance,
    uint32_t period, uint32_t swing, uint32_t step_index,
    uint8_t advances_index, uint32_t block_samples,
    const ric_midi_grid_segment_t *external_segment,
    ric_arp_timeline_crossing_t *crossings, uint32_t capacity,
    uint32_t *crossing_count, uint32_t *phase_after,
    uint32_t *next_step_index)
{
    ric_arp_timeline_crossing_t pending[RIC_ARP_TIMELINE_MAX_CROSSINGS];
    uint32_t count = 0u, phase, index, elapsed = 0u;
    if (!crossing_count || !phase_after || !next_step_index ||
        advances_index > 1u || !block_samples || block_samples > 65535u ||
        !period || swing >= period || period > 0xFFFFFFFFu - swing ||
        capacity > RIC_ARP_TIMELINE_MAX_CROSSINGS ||
        (capacity && !crossings) ||
        (external_segment &&
         (external_segment->block_samples != block_samples ||
          external_segment->phase_advance != phase_advance)))
        return 0;
    /* arp_step() uses 0x0FFFFFFF as its first-fire sentinel. The first
     * call fires once at block offset zero, discards the accumulated phase,
     * and bypasses external-clock crossing logic. Model that legacy edge
     * explicitly rather than rejecting it as an unnormalized phase. */
    if (phase_before == 0x0FFFFFFFu) {
        if (!capacity) return 0;
        pending[0].phase_threshold = 0u;
        pending[0].sample_offset = 0u;
        pending[0].step_index = step_index;
        *crossing_count = 1u;
        *phase_after = 0u;
        *next_step_index = advances_index ? step_index + 1u : step_index;
        crossings[0] = pending[0];
        return 1;
    }
    if (phase_advance > 0x7FFFFFFFu || phase_before > 0x7FFFFFFFu - phase_advance)
        return 0;
    phase = phase_before;
    index = step_index;
    while (1) {
        uint32_t duration = (index & 1u) ? period + swing : period - swing;
        uint32_t distance, threshold, offset;
        if (phase > duration)
            return 0; /* the incoming phase must be normalized for this parity */
        distance = duration - phase;
        if (phase_advance < distance)
            break;
        if (external_segment && phase_advance == distance &&
            !external_segment->include_segment_end)
            break; /* exact end-exclusive segment boundary is deferred */
        if (elapsed > 0x7FFFFFFFu - distance)
            return 0;
        elapsed += distance;
        if (!external_segment && elapsed >= block_samples)
            break; /* block-end crossing belongs to the next block */
        threshold = elapsed;
        if (count >= capacity || count >= RIC_ARP_TIMELINE_MAX_CROSSINGS)
            return 0;
        if (external_segment) {
            if (!ric_midi_grid_segment_threshold_offset(
                    external_segment, threshold, &offset))
                return 0;
        } else {
            if (threshold >= block_samples)
                return 0; /* exact block-end crossings are deferred below */
            offset = threshold;
        }
        pending[count].phase_threshold = threshold;
        pending[count].sample_offset = offset;
        pending[count].step_index = index;
        ++count;
        phase_advance -= distance;
        phase = 0u;
        if (advances_index)
            ++index;
    }
    *crossing_count = count;
    *phase_after = phase + phase_advance;
    *next_step_index = index;
    for (uint32_t i = 0u; i < count; ++i)
        crossings[i] = pending[i];
    return 1;
}


/* Most callers advance their index at every crossing. ARP is different:
 * arp_fire() advances arp_idx only when its held-note list is non-empty.
 * When the list is empty, clock crossings still consume phase but must keep
 * the same swing parity for the next interval. */
static inline int ric_arp_timeline_collect(
    uint32_t phase_before, uint32_t phase_advance,
    uint32_t period, uint32_t swing, uint32_t step_index,
    uint32_t block_samples,
    const ric_midi_grid_segment_t *external_segment,
    ric_arp_timeline_crossing_t *crossings, uint32_t capacity,
    uint32_t *crossing_count, uint32_t *phase_after,
    uint32_t *next_step_index)
{
    return ric_arp_timeline_collect_with_index_advance(
        phase_before, phase_advance, period, swing, step_index, 1u,
        block_samples, external_segment, crossings, capacity,
        crossing_count, phase_after, next_step_index);
}

/* Resolve a gate expiry in physical samples. A gate ending exactly at the
 * block boundary belongs to the next block, matching end-exclusive events. */
static inline int ric_arp_timeline_gate_expiry(
    uint32_t gate_start_offset, uint32_t gate_samples,
    uint32_t block_samples, uint32_t *sample_offset)
{
    uint32_t expiry;
    if (!sample_offset || !block_samples || block_samples > 65535u ||
        gate_start_offset >= block_samples || !gate_samples ||
        gate_samples > 65535u - gate_start_offset)
        return 0;
    expiry = gate_start_offset + gate_samples;
    if (expiry >= block_samples)
        return 0;
    *sample_offset = expiry;
    return 1;
}

#endif
