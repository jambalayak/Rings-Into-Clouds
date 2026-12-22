/* SPDX-License-Identifier: GPL-3.0-only
 * Coalesce coincident T1/T3 events before the Rings DSP boundary.
 */
#ifndef RIC_RINGS_STRUM_EVENT_COALESCER_H
#define RIC_RINGS_STRUM_EVENT_COALESCER_H

#include <stdint.h>
#include "rings_event_transaction.h"

/* The producer transaction stores T1 and T3 as separate ordered actions; T2 is reserved for the Marbles master clock.
 * The current Rings Part API represents a coincident pair as one physical
 * excitation with both source bits retained. This adapter converts that
 * representation without mutating the validated transaction.
 *
 * Same-offset events with overlapping source bits are rejected: a source
 * cannot be represented twice in the Part API's source mask. Output and
 * output_count are unchanged on every failure.
 */
static inline int ric_rings_strum_events_coalesce(
    const ric_rings_trigger_event_t *events,
    uint32_t event_count,
    uint32_t block_samples,
    ric_rings_trigger_event_t *output,
    uint32_t output_capacity,
    uint32_t *output_count)
{
    ric_rings_trigger_event_t pending[RIC_RINGS_STRUM_CAPACITY] = {0};
    uint32_t count = 0u;
    uint32_t i;

    if (!output_count || event_count > RIC_RINGS_STRUM_CAPACITY ||
        !block_samples || block_samples > 65535u ||
        (event_count && (!events || !output)))
        return 0;

    for (i = 0u; i < event_count; ++i) {
        const ric_rings_trigger_event_t *event = &events[i];
        if (event->sample_offset >= block_samples || event->reserved != 0u ||
            !event->trigger_mask ||
            (event->trigger_mask &
             (uint8_t)~(RIC_RINGS_STRUM_T1 | RIC_RINGS_STRUM_T3)) ||
            (i && event->sample_offset < events[i - 1u].sample_offset))
            return 0;

        if (count && pending[count - 1u].sample_offset == event->sample_offset) {
            if (pending[count - 1u].trigger_mask & event->trigger_mask)
                return 0;
            pending[count - 1u].trigger_mask |= event->trigger_mask;
        } else {
            pending[count++] = *event;
        }
    }

    if (count > output_capacity || (count && !output))
        return 0;
    for (i = 0u; i < count; ++i)
        output[i] = pending[i];
    *output_count = count;
    return 1;
}

#endif
