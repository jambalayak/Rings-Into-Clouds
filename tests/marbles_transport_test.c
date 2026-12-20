/* SPDX-License-Identifier: GPL-3.0-only
 * Host tests for the Marbles transport/event scheduler. */
#include <stdio.h>
#include "../firmware/src/marbles_transport.h"
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++fails; } } while (0)
int main(void)
{
    marbles_transport_t t;
    marbles_transport_init(&t);
    CHECK(marbles_transport_advance(&t, 1000u, 100u, 6u) == 0u);
    marbles_transport_start(&t);
    CHECK(marbles_transport_advance(&t, 99u, 100u, 0u) == 0u);
    CHECK(marbles_transport_advance(&t, 1u, 100u, 0u) == 1u);
    CHECK(marbles_transport_advance(&t, 250u, 100u, 0u) == 2u);
    CHECK(marbles_transport_advance(&t, 50u, 100u, 0u) == 1u);
    CHECK(marbles_transport_advance(&t, 10u, 200u, 0u) == 0u);
    CHECK(marbles_transport_advance(&t, 89u, 200u, 0u) == 0u);
    CHECK(marbles_transport_advance(&t, 1u, 200u, 0u) == 0u);
    CHECK(marbles_transport_advance(&t, 100u, 200u, 0u) == 1u);

    marbles_transport_set_external(&t, 1u);
    CHECK(marbles_transport_advance(&t, 100000u, 48000u, 5u) == 0u);
    CHECK(marbles_transport_advance(&t, 100000u, 48000u, 1u) == 1u);
    CHECK(marbles_transport_advance(&t, 0u, 48000u, 17u) == 2u);
    CHECK(marbles_transport_advance(&t, 0u, 48000u, 1u) == 1u);
    marbles_transport_set_external(&t, 0u);
    CHECK(marbles_transport_advance(&t, 99u, 100u, 0u) == 0u);
    CHECK(marbles_transport_advance(&t, 1u, 100u, 0u) == 1u);

    marbles_transport_stop(&t);
    CHECK(marbles_transport_advance(&t, 1000u, 100u, 24u) == 0u);
    marbles_transport_start(&t);
    CHECK(marbles_transport_advance(&t, 0u, 100u, 0u) == 0u);
    CHECK(marbles_transport_advance(&t, 100u, 100u, 0u) == 1u);
    /* Due events are retained, saturated, and drained one per block. */
    {
        marbles_event_queue_t q;
        marbles_event_queue_init(&q);
        CHECK(marbles_event_queue_take(&q) == 0u);
        marbles_event_queue_add(&q, 3u);
        CHECK(q.pending == 3u);
        CHECK(marbles_event_queue_take(&q) == 1u);
        CHECK(q.pending == 2u);
        marbles_event_queue_add(&q, 255u);
        CHECK(q.pending == 257u);
        CHECK(marbles_event_queue_take(&q) == 1u);
        CHECK(q.pending == 256u);
        marbles_event_queue_add(&q, 255u);
        CHECK(q.pending == 511u);
        q.pending = 65530u;
        marbles_event_queue_add(&q, 255u);
        CHECK(q.pending == 65535u);
        marbles_event_queue_add(&q, 1u);
        CHECK(q.pending == 65535u);
        marbles_event_queue_init(&q);
        CHECK(q.pending == 0u);
    }

    /* Sample-positioned internal events: offsets are zero-based in each
     * block, and fractional progress carries across block boundaries. */
    {
        uint32_t offsets[8], at;
        marbles_transport_init(&t);
        marbles_transport_start(&t);
        CHECK(marbles_transport_advance_internal_timed(&t, 32u, 100u, offsets, 8u) == 0u);
        CHECK(marbles_transport_advance_internal_timed(&t, 68u, 100u, offsets, 8u) == 1u);
        CHECK(offsets[0] == 67u);
        CHECK(marbles_transport_advance_internal_timed(&t, 250u, 100u, offsets, 8u) == 2u);
        CHECK(offsets[0] == 99u);
        CHECK(offsets[1] == 199u);
        CHECK(marbles_transport_advance_internal_timed(&t, 50u, 100u, offsets, 8u) == 1u);
        CHECK(offsets[0] == 49u);

        /* Insufficient capacity must not consume internal or external time;
         * the same input can be retried with a larger output array. */
        marbles_transport_init(&t);
        marbles_transport_start(&t);
        CHECK(marbles_transport_advance_internal_timed(&t, 250u, 100u, offsets, 1u) == 0u);
        CHECK(t.remaining_samples == 0u && t.interval_samples == 0u);
        CHECK(marbles_transport_advance_internal_timed(&t, 250u, 100u, offsets, 8u) == 2u);
        CHECK(offsets[0] == 99u && offsets[1] == 199u);

        /* Timed internal-clock interval changes preserve fractional phase.
         * A nonzero elapsed block is required to exercise rescaling. */
        marbles_transport_init(&t);
        marbles_transport_start(&t);
        CHECK(marbles_transport_advance_internal_timed(&t, 25u, 100u, offsets, 8u) == 0u);
        CHECK(t.interval_samples == 100u && t.remaining_samples == 75u);
        CHECK(marbles_transport_advance_internal_timed(&t, 1u, 200u, offsets, 8u) == 0u);
        CHECK(t.interval_samples == 200u && t.remaining_samples == 149u);

        /* Decrease uses round-half-up: 25/100 becomes 13/50, then
         * the one elapsed sample leaves 12. */
        marbles_transport_init(&t);
        marbles_transport_start(&t);
        CHECK(marbles_transport_advance_internal_timed(&t, 75u, 100u, offsets, 8u) == 0u);
        CHECK(t.interval_samples == 100u && t.remaining_samples == 25u);
        CHECK(marbles_transport_advance_internal_timed(&t, 1u, 50u, offsets, 8u) == 0u);
        CHECK(t.interval_samples == 50u && t.remaining_samples == 12u);

        /* Repeated interval changes retain the fractional phase. */
        marbles_transport_init(&t);
        marbles_transport_start(&t);
        CHECK(marbles_transport_advance_internal_timed(&t, 25u, 100u, offsets, 8u) == 0u);
        CHECK(marbles_transport_advance_internal_timed(&t, 1u, 200u, offsets, 8u) == 0u);
        CHECK(t.interval_samples == 200u && t.remaining_samples == 149u);
        CHECK(marbles_transport_advance_internal_timed(&t, 1u, 100u, offsets, 8u) == 0u);
        CHECK(t.interval_samples == 100u && t.remaining_samples == 74u);

        /* A rescaled remainder that rounds below one sample is clamped;
         * the due event and next interval remain correctly positioned. */
        marbles_transport_init(&t);
        marbles_transport_start(&t);
        t.interval_samples = 100u;
        t.remaining_samples = 1u;
        CHECK(marbles_transport_advance_internal_timed(&t, 1u, 10u, offsets, 8u) == 1u);
        CHECK(offsets[0] == 0u);
        CHECK(t.interval_samples == 10u && t.remaining_samples == 10u);

        /* Capacity failure after rescaling must roll back both timing fields. */
        marbles_transport_init(&t);
        marbles_transport_start(&t);
        CHECK(marbles_transport_advance_internal_timed(&t, 1u, 100u, offsets, 8u) == 0u);
        CHECK(t.interval_samples == 100u && t.remaining_samples == 99u);
        CHECK(marbles_transport_advance_internal_timed(&t, 1000u, 200u, offsets, 1u) == 0u);
        CHECK(t.interval_samples == 100u && t.remaining_samples == 99u);

        /* Existing MIDI queue timestamps are milliseconds, so mapping to
         * a 128-sample block is bounded by 1 ms timestamp granularity. */
        CHECK(marbles_transport_timestamp_offset(100u, 100u, 44100u, 128u) == 127u);
        CHECK(marbles_transport_timestamp_offset(101u, 100u, 44100u, 128u) == 83u);
        CHECK(marbles_transport_timestamp_offset(104u, 100u, 44100u, 128u) == 0u);
        CHECK(marbles_transport_timestamp_offset(2u, 0xFFFFFFFEu, 44100u, 128u) == 0u);

        /* External events are placed on the sixth accepted F8 pulse, not
         * approximated from a pulse count or audio-block boundary. */
        marbles_transport_set_external(&t, 1u);
        {
            const uint32_t p1[4] = {2u, 7u, 11u, 18u};
            const uint32_t p2[3] = {4u, 13u, 27u};
            CHECK(marbles_transport_advance_external_timed(&t, p1, 4u, 32u, offsets, 8u) == 0u);
            CHECK(marbles_transport_advance_external_timed(&t, p2, 3u, 32u, offsets, 8u) == 1u);
            CHECK(offsets[0] == 13u);
            {
                const uint32_t p3[11] = {0u, 2u, 4u, 6u, 8u, 10u, 12u, 14u, 16u, 18u, 20u};
                CHECK(marbles_transport_advance_external_timed(&t, p3, 11u, 32u, offsets, 1u) == 0u);
                CHECK(t.external_phase == 1u);
                CHECK(marbles_transport_advance_external_timed(&t, p3, 11u, 32u, offsets, 8u) == 2u);
                CHECK(offsets[0] == 8u && offsets[1] == 20u);
            }
        }

        /* A queued event keeps its sample position in the current block;
         * once it falls behind, it is delivered at the next block's start. */
        marbles_timed_event_queue_t tq;
        marbles_timed_event_queue_init(&tq);
        CHECK(marbles_timed_event_queue_push(&tq, 10u, 32u) == 1u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u);
        CHECK(at == 10u);
        CHECK(marbles_timed_event_queue_push(&tq, 20u, 32u) == 1u);
        marbles_timed_event_queue_advance(&tq, 32u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u);
        CHECK(at == 0u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 0u);
    }

    CHECK(marbles_transport_ticks_to_block_offset(10000u, 10000u, 544u, 32u) == 0u);
    CHECK(marbles_transport_ticks_to_block_offset(10000u, 10544u, 544u, 32u) == 1u);
    CHECK(marbles_transport_ticks_to_block_offset(10000u, 10001u, 544u, 32u) == 0u);
    CHECK(marbles_transport_ticks_to_block_offset(10000u, 9000u, 544u, 32u) == 0u);
    CHECK(marbles_transport_ticks_to_block_offset(0xFFFFFF00u, 0x00000120u, 544u, 32u) == 1u);
    CHECK(marbles_transport_ticks_to_block_offset(10000u, 10000u + 32u * 544u, 544u, 32u) == 31u);
    CHECK(marbles_transport_ticks_to_block_offset(10000u, 10000u, 0u, 32u) == 0u);
    CHECK(marbles_transport_ticks_to_block_offset(10000u, 10000u, 544u, 0u) == 0u);

    /* Timed queue capacity, FIFO ordering and circular-index wraparound. */
    {
        marbles_timed_event_queue_t tq;
        uint32_t i, at;
        marbles_timed_event_queue_init(&tq);
        for (i = 0u; i < MARBLES_TIMED_QUEUE_CAPACITY; ++i)
            CHECK(marbles_timed_event_queue_push(&tq, i % 32u, 32u) == 1u);
        CHECK(tq.count == MARBLES_TIMED_QUEUE_CAPACITY);
        CHECK(marbles_timed_event_queue_push(&tq, 0u, 32u) == 0u);
        CHECK(tq.count == MARBLES_TIMED_QUEUE_CAPACITY && tq.overflow == 1u);
        for (i = 0u; i < 32u; ++i) {
            CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u);
            CHECK(at == i % 32u);
        }
        /* head is now 32; the next 32 writes wrap the tail through index 0. */
        for (i = 0u; i < 32u; ++i)
            CHECK(marbles_timed_event_queue_push(&tq, 31u - (i % 32u), 32u) == 1u);
        CHECK(tq.count == MARBLES_TIMED_QUEUE_CAPACITY);
        for (i = 32u; i < 64u; ++i) {
            CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u);
            CHECK(at == i % 32u);
        }
        for (i = 0u; i < 32u; ++i) {
            CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u);
            CHECK(at == 31u - i);
        }
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 0u);
        marbles_timed_event_queue_init(&tq);
        CHECK(tq.count == 0u && tq.overflow == 0u);
    }

    /* Batch insertion is atomic and overflow drops stale backlog; invalid offsets reject the partial batch. */
    {
        marbles_timed_event_queue_t tq;
        uint32_t batch[3] = {2u, 7u, 11u};
        uint32_t at, i;
        marbles_timed_event_queue_init(&tq);
        for (i = 0u; i < MARBLES_TIMED_QUEUE_CAPACITY - 2u; ++i)
            CHECK(marbles_timed_event_queue_push(&tq, i % 32u, 32u) == 1u);
        CHECK(marbles_timed_event_queue_push_batch(&tq, batch, 3u, 32u) == 0u);
        CHECK(tq.count == 0u && tq.head == 0u && tq.overflow == 1u);
        CHECK(marbles_timed_event_queue_push_batch(&tq, batch, 3u, 32u) == 1u);
        CHECK(tq.count == 3u && tq.overflow == 1u);
        for (i = 0u; i < 3u; ++i) {
            CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u);
            CHECK(at == batch[i]);
        }
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 0u);
        marbles_timed_event_queue_init(&tq);
        CHECK(tq.overflow == 0u && tq.count == 0u);
    }

    /* The internal adapter's generated offsets use the trusted append path;
     * queue metadata and capacity remain fail-closed. */
    {
        marbles_timed_event_queue_t tq;
        marbles_transport_t mt;
        uint32_t offsets[8], at, due;
        marbles_timed_event_queue_init(&tq);
        marbles_transport_init(&mt);
        marbles_transport_start(&mt);
        due = marbles_transport_advance_internal_timed(&mt, 250u, 100u, offsets, 8u);
        CHECK(due == 2u && offsets[0] == 99u && offsets[1] == 199u);
        CHECK(marbles_timed_event_queue_push_generated_batch(&tq, offsets, due, 250u) == 1u);
        CHECK(tq.count == 2u);
        CHECK(marbles_timed_event_queue_take(&tq, 250u, &at) == 1u && at == 99u);
        CHECK(marbles_timed_event_queue_take(&tq, 250u, &at) == 1u && at == 199u);

        tq.count = MARBLES_TIMED_QUEUE_CAPACITY;
        CHECK(marbles_timed_event_queue_push_generated_batch(&tq, offsets, 1u, 250u) == 0u);
        CHECK(tq.head == 0u && tq.count == 0u && tq.old_count == 0u && tq.overflow == 1u);
        marbles_timed_event_queue_init(&tq);
        tq.head = MARBLES_TIMED_QUEUE_CAPACITY;
        CHECK(marbles_timed_event_queue_push_generated_batch(&tq, offsets, due, 250u) == 0u);
        CHECK(tq.head == 0u && tq.count == 0u && tq.old_count == 0u && tq.overflow == 1u);
    }

    /* Invalid offsets reject the complete batch without retaining old work. */
    {
        marbles_timed_event_queue_t tq;
        uint32_t batch[2] = {4u, 32u};
        marbles_timed_event_queue_init(&tq);
        CHECK(marbles_timed_event_queue_push(&tq, 8u, 32u) == 1u);
        CHECK(marbles_timed_event_queue_push_batch(&tq, batch, 2u, 32u) == 0u);
        CHECK(tq.count == 0u && tq.overflow == 1u);
    }

    /* A queued event survives multiple blocks and becomes due at offset zero. */
    {
        marbles_timed_event_queue_t tq;
        uint32_t at;
        marbles_timed_event_queue_init(&tq);
        CHECK(marbles_timed_event_queue_push(&tq, 31u, 32u) == 1u);
        CHECK(marbles_timed_event_queue_push(&tq, 0u, 32u) == 1u);
        marbles_timed_event_queue_advance(&tq, 32u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u && at == 0u);
        marbles_timed_event_queue_advance(&tq, UINT32_MAX);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u && at == 0u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 0u);
    }

    /* Advancing marks only the pre-existing FIFO prefix overdue. New events
     * retain their in-block offsets, and the next block ages the remainder. */
    {
        marbles_timed_event_queue_t tq;
        uint32_t batch[2] = {5u, 19u}, at;
        marbles_timed_event_queue_init(&tq);
        CHECK(marbles_timed_event_queue_push(&tq, 31u, 32u) == 1u);
        marbles_timed_event_queue_advance(&tq, 32u);
        CHECK(tq.old_count == 1u);
        CHECK(marbles_timed_event_queue_push_batch(&tq, batch, 2u, 32u) == 1u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u && at == 0u);
        CHECK(tq.old_count == 0u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u && at == 5u);
        marbles_timed_event_queue_advance(&tq, 32u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u && at == 0u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 0u);
    }

    /* A malformed batch is rejected atomically, including the overdue
     * FIFO prefix; a subsequent valid event must retain its real offset. */
    {
        marbles_timed_event_queue_t tq;
        uint32_t bad[2] = {7u, 32u}, unordered[2] = {12u, 4u};
        uint32_t good[1] = {11u}, at;
        marbles_timed_event_queue_init(&tq);
        CHECK(marbles_timed_event_queue_push(&tq, 31u, 32u) == 1u);
        marbles_timed_event_queue_advance(&tq, 32u);
        CHECK(tq.old_count == 1u);
        CHECK(marbles_timed_event_queue_push_batch(&tq, bad, 2u, 32u) == 0u);
        CHECK(tq.count == 0u && tq.old_count == 0u && tq.overflow == 1u);
        CHECK(marbles_timed_event_queue_push_batch(&tq, good, 1u, 32u) == 1u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u && at == 11u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 0u);
        marbles_timed_event_queue_init(&tq);
        CHECK(marbles_timed_event_queue_push_batch(&tq, bad, 2u, 32u) == 0u);
        CHECK(tq.count == 0u && tq.old_count == 0u && tq.overflow == 1u);
        marbles_timed_event_queue_init(&tq);
        CHECK(marbles_timed_event_queue_push_batch(&tq, unordered, 2u, 32u) == 0u);
        CHECK(tq.count == 0u && tq.old_count == 0u && tq.overflow == 1u);
    }

    /* MIDI input loss discards an incomplete six-pulse subdivision. */
    {
        marbles_transport_t mt;
        marbles_transport_init(&mt);
        marbles_transport_set_external(&mt, 1u);
        marbles_transport_start(&mt);
        mt.external_phase = 5u;
        marbles_transport_reset_external_phase(&mt);
        CHECK(mt.external_phase == 0u);
    }

    /* Invalid or unordered MIDI pulse offsets must not advance external phase. */
    {
        uint32_t bad_order[2] = {9u, 8u};
        uint32_t bad_range[1] = {32u};
        uint32_t bad_offsets[8];
        marbles_transport_init(&t);
        marbles_transport_start(&t);
        marbles_transport_set_external(&t, 1u);
        CHECK(marbles_transport_advance_external_timed(&t, bad_order, 2u, 32u, bad_offsets, 8u) == 0u);
        CHECK(t.external_phase == 0u);
        CHECK(marbles_transport_advance_external_timed(&t, bad_range, 1u, 32u, bad_offsets, 8u) == 0u);
        CHECK(t.external_phase == 0u);
    }


    /* MIDI transport commands are replayed at their sample offsets and in
     * FIFO order. Pulses before Start cannot leak into the restarted phase. */
    {
        marbles_transport_t mt;
        marbles_timed_event_queue_t tq;
        ric_midi_transport_timeline_t tl;
        uint32_t at;
        uint8_t flags;
        marbles_transport_init(&mt);
        marbles_transport_set_external(&mt, 1u);
        marbles_transport_start(&mt);
        mt.external_phase = 5u;
        marbles_timed_event_queue_init(&tq);
        ric_midi_transport_timeline_init(&tl);
        CHECK(ric_midi_transport_timeline_push(&tl, 1u, 32u, RIC_MIDI_TRANSPORT_CLOCK));
        CHECK(ric_midi_transport_timeline_push(&tl, 2u, 32u, RIC_MIDI_TRANSPORT_START));
        for (uint32_t i = 0u; i < 5u; ++i)
            CHECK(ric_midi_transport_timeline_push(&tl, 3u + i, 32u, RIC_MIDI_TRANSPORT_CLOCK));
        flags = marbles_transport_replay_midi_timeline(
            &mt, &tq, &tl, 32u);
        CHECK((flags & MARBLES_TIMELINE_RESET_GENERATOR) != 0u);
        CHECK(mt.running == 1u && mt.external_phase == 5u);
        CHECK(tq.count == 0u);
        /* Sixth pulse after Start produces one due event at its own offset. */
        ric_midi_transport_timeline_init(&tl);
        CHECK(ric_midi_transport_timeline_push(&tl, 9u, 32u, RIC_MIDI_TRANSPORT_CLOCK));
        flags = marbles_transport_replay_midi_timeline(
            &mt, &tq, &tl, 32u);
        CHECK(flags == 0u && mt.external_phase == 0u && tq.count == 1u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u && at == 9u);
    }

    /* Stop discards due work; Continue restarts from phase zero, while a
     * Continue received during RUN preserves the existing subdivision. */
    {
        marbles_transport_t mt;
        marbles_timed_event_queue_t tq;
        ric_midi_transport_timeline_t tl;
        uint32_t at;
        uint8_t flags;
        marbles_transport_init(&mt);
        marbles_transport_set_external(&mt, 1u);
        marbles_timed_event_queue_init(&tq);
        ric_midi_transport_timeline_init(&tl);
        CHECK(ric_midi_transport_timeline_push(&tl, 0u, 64u, RIC_MIDI_TRANSPORT_START));
        for (uint32_t i = 0u; i < 6u; ++i)
            CHECK(ric_midi_transport_timeline_push(&tl, i + 1u, 64u, RIC_MIDI_TRANSPORT_CLOCK));
        CHECK(ric_midi_transport_timeline_push(&tl, 8u, 64u, RIC_MIDI_TRANSPORT_STOP));
        flags = marbles_transport_replay_midi_timeline(
            &mt, &tq, &tl, 64u);
        CHECK((flags & MARBLES_TIMELINE_RESET_GENERATOR) != 0u);
        CHECK(mt.running == 0u && mt.external_phase == 0u && tq.count == 0u);

        ric_midi_transport_timeline_init(&tl);
        CHECK(ric_midi_transport_timeline_push(&tl, 0u, 64u, RIC_MIDI_TRANSPORT_CONTINUE));
        for (uint32_t i = 0u; i < 5u; ++i)
            CHECK(ric_midi_transport_timeline_push(&tl, i + 1u, 64u, RIC_MIDI_TRANSPORT_CLOCK));
        CHECK(marbles_transport_replay_midi_timeline(
            &mt, &tq, &tl, 64u) & MARBLES_TIMELINE_RESET_GENERATOR);
        CHECK(mt.running == 1u && mt.external_phase == 5u);

        ric_midi_transport_timeline_init(&tl);
        CHECK(ric_midi_transport_timeline_push(&tl, 6u, 64u, RIC_MIDI_TRANSPORT_CONTINUE));
        CHECK(ric_midi_transport_timeline_push(&tl, 7u, 64u, RIC_MIDI_TRANSPORT_CLOCK));
        flags = marbles_transport_replay_midi_timeline(
            &mt, &tq, &tl, 64u);
        CHECK(flags == 0u && mt.external_phase == 0u && tq.count == 1u);
        CHECK(marbles_timed_event_queue_take(&tq, 64u, &at) == 1u && at == 7u);
    }

    /* Coincident events preserve FIFO semantics: F8 then Start is discarded;
     * Start then F8 contributes to the new phase. Timeline overflow fails closed. */
    {
        marbles_transport_t mt;
        marbles_timed_event_queue_t tq;
        ric_midi_transport_timeline_t tl;
        
        uint8_t flags;
        marbles_transport_init(&mt);
        marbles_transport_set_external(&mt, 1u);
        marbles_transport_start(&mt);
        mt.external_phase = 5u;
        marbles_timed_event_queue_init(&tq);
        ric_midi_transport_timeline_init(&tl);
        CHECK(ric_midi_transport_timeline_push(&tl, 4u, 32u, RIC_MIDI_TRANSPORT_CLOCK));
        CHECK(ric_midi_transport_timeline_push(&tl, 4u, 32u, RIC_MIDI_TRANSPORT_START));
        flags = marbles_transport_replay_midi_timeline(
            &mt, &tq, &tl, 32u);
        CHECK((flags & MARBLES_TIMELINE_RESET_GENERATOR) != 0u);
        CHECK(mt.external_phase == 0u && tq.count == 0u);

        ric_midi_transport_timeline_init(&tl);
        CHECK(ric_midi_transport_timeline_push(&tl, 4u, 32u, RIC_MIDI_TRANSPORT_START));
        CHECK(ric_midi_transport_timeline_push(&tl, 4u, 32u, RIC_MIDI_TRANSPORT_CLOCK));
        (void)marbles_transport_replay_midi_timeline(
            &mt, &tq, &tl, 32u);
        CHECK(mt.external_phase == 1u);

        tl.overflow = 1u;
        flags = marbles_transport_replay_midi_timeline(
            &mt, &tq, &tl, 32u);
        CHECK((flags & MARBLES_TIMELINE_OVERFLOW) != 0u);
        CHECK((flags & MARBLES_TIMELINE_RESET_GENERATOR) != 0u);
        CHECK(mt.running == 0u && tq.count == 0u);
    }

    /* Replay MIDI transport commands and clocks in FIFO order within one block. */
    {
        ric_midi_transport_timeline_t timeline;
        marbles_timed_event_queue_t tq;
        uint32_t at;
        uint8_t flags;
        marbles_transport_init(&t);
        marbles_transport_set_external(&t, 1u);
        marbles_transport_start(&t);
        marbles_timed_event_queue_init(&tq);
        t.external_phase = 5u;
        ric_midi_transport_timeline_init(&timeline);
        CHECK(ric_midi_transport_timeline_push(&timeline, 1u, 32u, RIC_MIDI_TRANSPORT_CLOCK));
        CHECK(ric_midi_transport_timeline_push(&timeline, 2u, 32u, RIC_MIDI_TRANSPORT_START));
        for (uint32_t i = 0u; i < 6u; ++i)
            CHECK(ric_midi_transport_timeline_push(&timeline, 3u + i, 32u, RIC_MIDI_TRANSPORT_CLOCK));
        flags = marbles_transport_replay_midi_timeline(
            &t, &tq, &timeline, 32u);
        CHECK((flags & MARBLES_TIMELINE_RESET_GENERATOR) != 0u);
        CHECK(t.running && t.external_phase == 0u);
        CHECK(tq.count == 1u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u && at == 8u);

        /* Stop discards any events accumulated earlier in the same block. */
        marbles_transport_start(&t);
        marbles_timed_event_queue_init(&tq);
        ric_midi_transport_timeline_init(&timeline);
        CHECK(ric_midi_transport_timeline_push(&timeline, 0u, 32u, RIC_MIDI_TRANSPORT_START));
        for (uint32_t i = 0u; i < 6u; ++i)
            CHECK(ric_midi_transport_timeline_push(&timeline, 1u + i, 32u, RIC_MIDI_TRANSPORT_CLOCK));
        CHECK(ric_midi_transport_timeline_push(&timeline, 7u, 32u, RIC_MIDI_TRANSPORT_STOP));
        flags = marbles_transport_replay_midi_timeline(
            &t, &tq, &timeline, 32u);
        CHECK((flags & MARBLES_TIMELINE_RESET_GENERATOR) != 0u);
        CHECK(!t.running && tq.count == 0u);

        /* Stop then Continue starts a fresh phase; six later clocks make one event. */
        marbles_transport_start(&t);
        marbles_timed_event_queue_init(&tq);
        ric_midi_transport_timeline_init(&timeline);
        CHECK(ric_midi_transport_timeline_push(&timeline, 0u, 32u, RIC_MIDI_TRANSPORT_STOP));
        CHECK(ric_midi_transport_timeline_push(&timeline, 1u, 32u, RIC_MIDI_TRANSPORT_CONTINUE));
        for (uint32_t i = 0u; i < 6u; ++i)
            CHECK(ric_midi_transport_timeline_push(&timeline, 2u + i, 32u, RIC_MIDI_TRANSPORT_CLOCK));
        flags = marbles_transport_replay_midi_timeline(
            &t, &tq, &timeline, 32u);
        CHECK((flags & MARBLES_TIMELINE_RESET_GENERATOR) != 0u);
        CHECK(t.running && t.external_phase == 0u && tq.count == 1u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 1u && at == 7u);

        /* Continue while already running preserves the partial six-pulse phase. */
        marbles_transport_start(&t);
        t.external_phase = 3u;
        marbles_timed_event_queue_init(&tq);
        ric_midi_transport_timeline_init(&timeline);
        CHECK(ric_midi_transport_timeline_push(&timeline, 0u, 32u, RIC_MIDI_TRANSPORT_CONTINUE));
        for (uint32_t i = 0u; i < 3u; ++i)
            CHECK(ric_midi_transport_timeline_push(&timeline, 1u + i, 32u, RIC_MIDI_TRANSPORT_CLOCK));
        flags = marbles_transport_replay_midi_timeline(
            &t, &tq, &timeline, 32u);
        CHECK((flags & MARBLES_TIMELINE_RESET_GENERATOR) == 0u);
        CHECK(t.running && t.external_phase == 0u && tq.count == 1u);

        /* Equal-offset order is wire order: pulse then Start is cleared,
         * whereas Start then pulse leaves one pulse in the new phase. */
        marbles_transport_start(&t);
        t.external_phase = 5u;
        marbles_timed_event_queue_init(&tq);
        ric_midi_transport_timeline_init(&timeline);
        CHECK(ric_midi_transport_timeline_push(&timeline, 4u, 32u, RIC_MIDI_TRANSPORT_CLOCK));
        CHECK(ric_midi_transport_timeline_push(&timeline, 4u, 32u, RIC_MIDI_TRANSPORT_START));
        (void)marbles_transport_replay_midi_timeline(
            &t, &tq, &timeline, 32u);
        CHECK(t.external_phase == 0u && tq.count == 0u);
        ric_midi_transport_timeline_init(&timeline);
        CHECK(ric_midi_transport_timeline_push(&timeline, 4u, 32u, RIC_MIDI_TRANSPORT_START));
        CHECK(ric_midi_transport_timeline_push(&timeline, 4u, 32u, RIC_MIDI_TRANSPORT_CLOCK));
        (void)marbles_transport_replay_midi_timeline(
            &t, &tq, &timeline, 32u);
        CHECK(t.external_phase == 1u && tq.count == 0u);

        /* An incomplete/overflowed timeline fails closed and clears queued work. */
        CHECK(marbles_timed_event_queue_push(&tq, 3u, 32u));
        timeline.overflow = 1u;
        flags = marbles_transport_replay_midi_timeline(
            &t, &tq, &timeline, 32u);
        CHECK((flags & (MARBLES_TIMELINE_OVERFLOW | MARBLES_TIMELINE_RESET_GENERATOR)) ==
              (MARBLES_TIMELINE_OVERFLOW | MARBLES_TIMELINE_RESET_GENERATOR));
        CHECK(!t.running && tq.count == 0u);
    }

    /* Corrupted public queue metadata fails closed before indexing or
     * unsigned capacity subtraction can observe an invalid count. */
    {
        marbles_timed_event_queue_t tq;
        uint32_t batch[1] = {7u}, at = 99u;
        marbles_timed_event_queue_init(&tq);
        tq.count = (uint8_t)(MARBLES_TIMED_QUEUE_CAPACITY + 1u);
        CHECK(marbles_timed_event_queue_push_batch(&tq, batch, 1u, 32u) == 0u);
        CHECK(tq.head == 0u && tq.count == 0u && tq.old_count == 0u && tq.overflow == 1u);

        marbles_timed_event_queue_init(&tq);
        tq.count = 1u;
        tq.old_count = 2u;
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 0u);
        CHECK(tq.head == 0u && tq.count == 0u && tq.old_count == 0u && tq.overflow == 1u);

        marbles_timed_event_queue_init(&tq);
        tq.head = MARBLES_TIMED_QUEUE_CAPACITY;
        marbles_timed_event_queue_advance(&tq, 32u);
        CHECK(tq.head == 0u && tq.count == 0u && tq.old_count == 0u && tq.overflow == 1u);
    }

    /* External replay fails closed if its event queue is full or corrupt. */
    {
        marbles_transport_t mt;
        marbles_timed_event_queue_t tq;
        ric_midi_transport_timeline_t tl;
        uint8_t flags;
        marbles_transport_init(&mt);
        marbles_transport_set_external(&mt, 1u);
        marbles_transport_start(&mt);
        mt.external_phase = 5u;
        marbles_timed_event_queue_init(&tq);
        for (uint32_t i = 0u; i < MARBLES_TIMED_QUEUE_CAPACITY; ++i)
            CHECK(marbles_timed_event_queue_push(&tq, i % 32u, 32u) == 1u);
        ric_midi_transport_timeline_init(&tl);
        CHECK(ric_midi_transport_timeline_push(&tl, 9u, 32u, RIC_MIDI_TRANSPORT_CLOCK));
        flags = marbles_transport_replay_midi_timeline(&mt, &tq, &tl, 32u);
        CHECK((flags & MARBLES_TIMELINE_RESET_GENERATOR) != 0u);
        CHECK(mt.external_phase == 0u);
        CHECK(tq.head == 0u && tq.count == 0u && tq.old_count == 0u && tq.overflow == 1u);

        marbles_transport_start(&mt);
        marbles_timed_event_queue_init(&tq);
        tq.count = (uint8_t)(MARBLES_TIMED_QUEUE_CAPACITY + 1u);
        ric_midi_transport_timeline_init(&tl);
        flags = marbles_transport_replay_midi_timeline(&mt, &tq, &tl, 32u);
        CHECK((flags & (MARBLES_TIMELINE_OVERFLOW | MARBLES_TIMELINE_RESET_GENERATOR)) ==
              (MARBLES_TIMELINE_OVERFLOW | MARBLES_TIMELINE_RESET_GENERATOR));
        CHECK(!mt.running);
        CHECK(tq.head == 0u && tq.count == 0u && tq.old_count == 0u && tq.overflow == 1u);
    }

    /* Changing clock source discards events queued by the old source,
     * resets phase, and leaves repeated selection of the same source inert. */
    {
        marbles_transport_t mt;
        marbles_timed_event_queue_t tq;
        marbles_transport_init(&mt);
        marbles_timed_event_queue_init(&tq);
        marbles_transport_start(&mt);
        mt.external_phase = 4u;
        CHECK(marbles_timed_event_queue_push(&tq, 17u, 32u) == 1u);
        CHECK(marbles_transport_select_clock(&mt, &tq, 1u) == 1u);
        CHECK(mt.external == 1u && mt.external_phase == 0u);
        CHECK(mt.remaining_samples == 0u && mt.interval_samples == 0u);
        CHECK(tq.head == 0u && tq.count == 0u && tq.old_count == 0u && tq.overflow == 0u);
        mt.external_phase = 3u;
        CHECK(marbles_timed_event_queue_push(&tq, 9u, 32u) == 1u);
        CHECK(marbles_transport_select_clock(&mt, &tq, 1u) == 0u);
        CHECK(mt.external_phase == 3u && tq.count == 1u);
        CHECK(marbles_transport_select_clock(&mt, &tq, 0u) == 1u);
        CHECK(mt.external == 0u && mt.external_phase == 0u && tq.count == 0u);
    }

    /* Exercise the exact disabled transition called by events_block(). */
    {
        marbles_transport_t mt;
        marbles_timed_event_queue_t tq;
        uint8_t runtime_playing;
        uint32_t offsets[1], at;

        /* Internal clock: stop and flush once; repeated disabled blocks are inert. */
        marbles_transport_init(&mt);
        marbles_timed_event_queue_init(&tq);
        marbles_transport_start(&mt);
        runtime_playing = 1u;
        CHECK(marbles_timed_event_queue_push(&tq, 7u, 32u) == 1u);
        CHECK(marbles_transport_disable(&mt, &tq, &runtime_playing) == 1u);
        CHECK(!mt.running && !runtime_playing && tq.count == 0u && tq.old_count == 0u);
        CHECK(marbles_transport_disable(&mt, &tq, &runtime_playing) == 0u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 0u);

        /* External clock: disabling clears partial pulse phase and queued work. */
        marbles_transport_set_external(&mt, 1u);
        marbles_transport_start(&mt);
        runtime_playing = 1u;
        mt.external_phase = 5u;
        CHECK(marbles_timed_event_queue_push(&tq, 12u, 32u) == 1u);
        CHECK(marbles_transport_disable(&mt, &tq, &runtime_playing) == 1u);
        CHECK(!mt.running && mt.external_phase == 0u && tq.count == 0u);

        /* A source change made while disabled is reconciled on re-enable. */
        CHECK(marbles_transport_disable(&mt, &tq, &runtime_playing) == 0u);
        CHECK(marbles_transport_select_clock(&mt, &tq, 0u) == 1u);
        CHECK(mt.external == 0u && tq.count == 0u);
        marbles_transport_start(&mt);
        CHECK(marbles_transport_advance_internal_timed(&mt, 1u, 100u,
                                                       offsets, 1u) == 0u);
        CHECK(mt.running && mt.remaining_samples == 99u);
        CHECK(marbles_timed_event_queue_take(&tq, 32u, &at) == 0u);

        /* Disabled at startup is an empty, constant-time no-op. */
        marbles_transport_init(&mt);
        marbles_timed_event_queue_init(&tq);
        runtime_playing = 0u;
        CHECK(marbles_transport_disable(&mt, &tq, &runtime_playing) == 0u);
        CHECK(!mt.running && tq.count == 0u);
    }

    if (fails) return 1;
    puts("Marbles transport scheduler: all tests passed");
    return 0;
}
