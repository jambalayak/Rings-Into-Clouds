// SPDX-License-Identifier: GPL-3.0-only
// Host tests for the T1/T2 event representation at the Rings DSP boundary.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "firmware/src/rings_strum_event_coalescer.h"

static ric_rings_trigger_event_t event(uint16_t offset, uint8_t mask)
{
    ric_rings_trigger_event_t value = {offset, mask, 0u};
    return value;
}

int main(void)
{
    ric_rings_trigger_event_t input[3];
    ric_rings_trigger_event_t output[2];
    uint32_t count = 99u;

    /* A single already-combined event remains unchanged. */
    input[0] = event(3u, RIC_RINGS_STRUM_T1 | RIC_RINGS_STRUM_T2);
    memset(output, 0, sizeof(output));
    assert(ric_rings_strum_events_coalesce(input, 1u, 24u,
        output, 2u, &count));
    assert(count == 1u && output[0].sample_offset == 3u &&
           output[0].trigger_mask == 3u);

    /* Separate same-sample T1 and T2 actions become one physical trigger. */
    input[0] = event(7u, RIC_RINGS_STRUM_T1);
    input[1] = event(7u, RIC_RINGS_STRUM_T2);
    assert(ric_rings_strum_events_coalesce(input, 2u, 24u,
        output, 2u, &count));
    assert(count == 1u && output[0].sample_offset == 7u &&
           output[0].trigger_mask == 3u);

    /* Reverse source order has the same combined representation. */
    input[0] = event(7u, RIC_RINGS_STRUM_T2);
    input[1] = event(7u, RIC_RINGS_STRUM_T1);
    assert(ric_rings_strum_events_coalesce(input, 2u, 24u,
        output, 2u, &count));
    assert(count == 1u && output[0].trigger_mask == 3u);

    /* Distinct offsets remain distinct and ordered. */
    input[0] = event(2u, RIC_RINGS_STRUM_T1);
    input[1] = event(19u, RIC_RINGS_STRUM_T2);
    assert(ric_rings_strum_events_coalesce(input, 2u, 24u,
        output, 2u, &count));
    assert(count == 2u && output[0].sample_offset == 2u &&
           output[0].trigger_mask == RIC_RINGS_STRUM_T1 &&
           output[1].sample_offset == 19u &&
           output[1].trigger_mask == RIC_RINGS_STRUM_T2);

    /* Empty input is valid and does not require an output array. */
    count = 99u;
    assert(ric_rings_strum_events_coalesce(NULL, 0u, 24u,
        NULL, 0u, &count));
    assert(count == 0u);

    /* Repeating one source at the same offset cannot be represented as a mask. */
    input[0] = event(5u, RIC_RINGS_STRUM_T1);
    input[1] = event(5u, RIC_RINGS_STRUM_T1);
    output[0] = event(21u, RIC_RINGS_STRUM_T2);
    count = 77u;
    {
        ric_rings_trigger_event_t before = output[0];
        assert(!ric_rings_strum_events_coalesce(input, 2u, 24u,
            output, 2u, &count));
        assert(memcmp(&output[0], &before, sizeof(before)) == 0);
        assert(count == 77u);
    }

    /* All rejection paths preserve both output and count. */
    input[0] = event(9u, RIC_RINGS_STRUM_T1);
    input[1] = event(8u, RIC_RINGS_STRUM_T2);
    output[0] = event(21u, RIC_RINGS_STRUM_T2);
    count = 66u;
    {
        ric_rings_trigger_event_t before = output[0];
        assert(!ric_rings_strum_events_coalesce(input, 2u, 24u,
            output, 2u, &count));
        assert(memcmp(&output[0], &before, sizeof(before)) == 0);
        assert(count == 66u);
    }

    input[0] = event(24u, RIC_RINGS_STRUM_T1);
    count = 55u;
    assert(!ric_rings_strum_events_coalesce(input, 1u, 24u,
        output, 2u, &count));
    assert(count == 55u);

    input[0] = event(4u, RIC_RINGS_STRUM_T1);
    input[0].reserved = 1u;
    assert(!ric_rings_strum_events_coalesce(input, 1u, 24u,
        output, 2u, &count));

    input[0] = event(4u, 4u);
    assert(!ric_rings_strum_events_coalesce(input, 1u, 24u,
        output, 2u, &count));

    input[0] = event(4u, RIC_RINGS_STRUM_T1);
    input[1] = event(5u, RIC_RINGS_STRUM_T2);
    assert(!ric_rings_strum_events_coalesce(input, 2u, 24u,
        output, 1u, &count));

    assert(!ric_rings_strum_events_coalesce(input, 3u, 24u,
        output, 2u, &count));
    assert(!ric_rings_strum_events_coalesce(input, 1u, 0u,
        output, 2u, &count));

    puts("Rings strum event coalescer tests passed");
    return 0;
}
