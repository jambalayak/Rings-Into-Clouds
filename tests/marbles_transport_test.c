/* SPDX-License-Identifier: GPL-3.0-only
 * Host tests for the Marbles transport/event scheduler. */
#include <stdio.h>
#include <string.h>
#include "../firmware/src/marbles_transport.h"
#include "../firmware/src/marbles_runtime_resume.h"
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
    /* A project resume clears scheduler transients but leaves the saved
     * generator state untouched for its first post-load PLAY. */
    {
        marbles_transport_t rt;
        marbles_event_queue_t rq;
        marbles_event_t pending = {123u, 72u, 1u, 1u, 9u};
        marbles_engine_t engine, saved;
        uint32_t interval = 456u;
        uint8_t playing = 1u, note = 72u, gate = 1u, pulse = 1u, step = 9u;
        marbles_transport_init(&rt);
        marbles_transport_start(&rt);
        marbles_event_queue_init(&rq);
        marbles_event_queue_add(&rq, 4u);
        marbles_engine_init(&engine, 0x12345678u);
        engine.step = 7u;
        engine.memory_count = 3u;
        engine.memory_note[0] = 64u;
        engine.memory_gate[0] = 1u;
        saved = engine;
        marbles_runtime_resume_reset(&rt, &rq, &pending, &interval,
            &playing, &note, &gate, &pulse, &step);
        CHECK(!rt.running && rt.remaining_samples == 0u && rt.external_phase == 0u);
        CHECK(rq.pending == 0u);
        CHECK(pending.interval_samples == 0u && pending.note == 60u && pending.gate == 0u);
        CHECK(interval == 0u && playing == 0u);
        CHECK(note == 60u && gate == 0u && pulse == 0u && step == 0u);
        CHECK(memcmp(&engine, &saved, sizeof engine) == 0);
    }
    if (fails) return 1;
    puts("Marbles transport scheduler and project resume: all tests passed");
    return 0;
}
