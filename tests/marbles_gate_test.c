/* SPDX-License-Identifier: GPL-3.0-only
 * Host tests for the domain-neutral Marbles gate-duration adapter. */
#include <stdio.h>
#include "../firmware/src/marbles_gate.h"
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++fails; } } while (0)
int main(void)
{
    marbles_gate_t g;
    marbles_gate_init(&g);
    CHECK(!g.active && g.remaining == 0u);
    CHECK(marbles_gate_advance(&g, 100u) == 0u);
    marbles_gate_trigger(&g, 1u, 9u);
    CHECK(g.active && g.remaining == 5u);
    CHECK(marbles_gate_advance(&g, 2u) == 0u && g.remaining == 3u);
    CHECK(marbles_gate_advance(&g, 2u) == 0u && g.remaining == 1u);
    CHECK(marbles_gate_advance(&g, 1u) == 1u && !g.active);
    CHECK(marbles_gate_advance(&g, 1u) == 0u);

    marbles_gate_trigger(&g, 1u, 10u);
    CHECK(g.remaining == 5u);
    marbles_gate_trigger(&g, 1u, 4u);
    CHECK(g.remaining == 2u); /* retrigger replaces the previous gate */
    marbles_gate_trigger(&g, 0u, 20u);
    CHECK(g.remaining == 2u); /* a skipped random gate does not cut a held gate */
    CHECK(marbles_gate_cancel(&g) == 1u);
    CHECK(marbles_gate_cancel(&g) == 0u);
    CHECK(!g.active && !g.remaining);

    marbles_gate_trigger(&g, 1u, 1u);
    CHECK(g.remaining == 1u); /* minimum one tick */
    CHECK(marbles_gate_advance(&g, 1u) == 1u);
    marbles_gate_trigger(&g, 1u, 100u);
    CHECK(marbles_gate_advance(&g, 99u) == 0u);
    CHECK(marbles_gate_advance(&g, 1u) == 1u);
    if (fails) return 1;
    puts("Marbles gate adapter: all tests passed");
    return 0;
}
