/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include "marbles_runtime_outputs.h"

int main(void)
{
    volatile marbles_runtime_output_snapshot_t snapshot = {0};
    marbles_runtime_output_t output = {0};
    uint32_t odd = marbles_runtime_output_write_begin(&snapshot);
    assert(odd & 1u);
    snapshot.sample_offset = 37u;
    snapshot.x1 = -123;
    snapshot.x2 = 456;
    snapshot.x3 = -789;
    snapshot.y = 321;
    snapshot.t1 = 1u;
    snapshot.t2 = 1u;
    snapshot.t3 = 0u;

    /* An in-progress write is never exposed as a valid snapshot. */
    assert(!marbles_runtime_output_read(&snapshot, &output));
    marbles_runtime_output_write_end(&snapshot, odd);
    assert(marbles_runtime_output_read(&snapshot, &output));
    assert(output.sample_offset == 37u);
    assert(output.x1 == -123 && output.x2 == 456 && output.x3 == -789);
    assert(output.y == 321);
    assert(output.t1 == 1u && output.t2 == 1u && output.t3 == 0u);
    assert(!marbles_runtime_output_read(&snapshot, 0));
    assert(!marbles_runtime_output_read(0, &output));

    /* The SPSC queue preserves every sample-positioned record in FIFO order. */
    {
        volatile marbles_runtime_event_queue_t queue = {0};
        marbles_runtime_event_t input = {0}, output = {0};
        uint32_t i;
        marbles_runtime_event_queue_init(&queue);
        for (i = 0u; i < 3u; ++i) {
            input.sample_offset = i * 17u;
            input.sample_ticks = 100000u + i * 17u * 544u;
            input.note = (uint8_t)(48u + i);
            input.x1 = (int16_t)(-100 - (int32_t)i);
            input.x2 = (int16_t)(200 + (int32_t)i);
            input.x3 = (int16_t)(-300 - (int32_t)i);
            input.y = (int16_t)(400 + (int32_t)i);
            input.t1 = (uint8_t)(i & 1u);
            input.t2 = 1u;
            input.t3 = (uint8_t)((i + 1u) & 1u);
            assert(marbles_runtime_event_queue_push(&queue, &input));
        }
        for (i = 0u; i < 3u; ++i) {
            assert(marbles_runtime_event_queue_pop(&queue, &output) == 1u);
            assert(output.sample_offset == i * 17u);
            assert(output.sample_ticks == 100000u + i * 17u * 544u);
            assert(output.note == (uint8_t)(48u + i));
            assert(output.x1 == (int16_t)(-100 - (int32_t)i));
            assert(output.x2 == (int16_t)(200 + (int32_t)i));
            assert(output.x3 == (int16_t)(-300 - (int32_t)i));
            assert(output.y == (int16_t)(400 + (int32_t)i));
            assert(output.t1 == (uint8_t)(i & 1u));
            assert(output.t2 == 1u);
            assert(output.t3 == (uint8_t)((i + 1u) & 1u));
        }
        assert(marbles_runtime_event_queue_pop(&queue, &output) == 0u);

        /* Repeated push/pop crosses the circular index boundary safely. */
        for (i = 0u; i < 3u * MARBLES_RUNTIME_EVENT_CAPACITY; ++i) {
            input.sample_offset = i;
            input.sample_ticks = 200000u + i * 544u;
            assert(marbles_runtime_event_queue_push(&queue, &input));
            assert(marbles_runtime_event_queue_pop(&queue, &output) == 1u);
            assert(output.sample_offset == i && output.sample_ticks == 200000u + i * 544u);
        }

        /* Full queue never overwrites unread records. Overflow is reported
         * once and causes the consumer to discard the incomplete batch. */
        for (i = 0u; i < MARBLES_RUNTIME_EVENT_CAPACITY; ++i) {
            input.sample_offset = i + 1000u;
            input.sample_ticks = 300000u + i * 544u;
            assert(marbles_runtime_event_queue_push(&queue, &input));
        }
        assert(!marbles_runtime_event_queue_push(&queue, &input));
        assert(marbles_runtime_event_queue_pop(&queue, &output) == 2u);
        assert(marbles_runtime_event_queue_pop(&queue, &output) == 0u);
        assert(marbles_runtime_event_queue_push(&queue, &input));
        assert(marbles_runtime_event_queue_pop(&queue, &output) == 1u);
        assert(output.sample_offset == input.sample_offset && output.sample_ticks == input.sample_ticks);

        /* A transport stop/restart invalidates the old output epoch. */
        input.sample_offset = 9u;
        input.sample_ticks = 400000u;
        assert(marbles_runtime_event_queue_push(&queue, &input));
        marbles_runtime_event_queue_invalidate(&queue);
        /* A new-epoch record queued before acknowledgement must survive. */
        input.sample_offset = 12u;
        input.sample_ticks = 500000u;
        assert(marbles_runtime_event_queue_push(&queue, &input));
        assert(marbles_runtime_event_queue_pop(&queue, &output) == 2u);
        assert(marbles_runtime_event_queue_pop(&queue, &output) == 1u);
        assert(output.sample_offset == 12u && output.sample_ticks == 500000u);
    }

    return 0;
}
