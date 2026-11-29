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
    if (fails) return 1;
    puts("Marbles transport scheduler: all tests passed");
    return 0;
}
