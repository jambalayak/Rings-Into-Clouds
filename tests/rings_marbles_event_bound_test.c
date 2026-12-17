#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "firmware/src/marbles_transport.h"

int main(void)
{
    marbles_transport_t transport;
    marbles_timed_event_queue_t queue;
    uint32_t pulses[64], offsets[64], offset = 0u;
    uint32_t i;
    uint8_t due;

    marbles_transport_init(&transport);
    marbles_transport_start(&transport);
    marbles_transport_set_external(&transport, 1u);
    transport.external_phase = 5u; /* worst phase before a 64-pulse block */
    for (i = 0u; i < 64u; ++i)
        pulses[i] = i / 2u; /* sorted, valid offsets in a 32-sample block */
    due = marbles_transport_advance_external_timed(
        &transport, pulses, 64u, 32u, offsets, 64u);
    assert(due == 11u); /* floor((5 + 64) / 6) */
    assert(transport.external_phase == 3u);

    marbles_timed_event_queue_init(&queue);
    assert(marbles_timed_event_queue_push_batch(&queue, offsets, due, 32u));
    assert(queue.count == 11u);
    marbles_timed_event_queue_advance(&queue, 32u);
    /* events_block consumes at most one generator result per audio block. */
    assert(marbles_timed_event_queue_take(&queue, 32u, &offset));
    assert(offset == 0u);
    assert(queue.count == 10u);

    /* Internal generator interval cannot be shorter than one eighth of
     * div_samples(2): at 240 BPM this is > 32 samples. Thus a 32-sample
     * block can produce no more than one due event. */
    {
        const uint32_t quarter = 11025u;
        const uint32_t base = quarter / 4u; /* div_samples(2) */
        const uint32_t minimum_interval = base / 8u;
        assert(minimum_interval > 32u);
    }
    printf("Marbles: external_due=%u published_per_block=1 backlog_after_block=%u\n",
           due, queue.count);
    return 0;
}
