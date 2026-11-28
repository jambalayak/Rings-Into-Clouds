/* SPDX-License-Identifier: GPL-3.0-only
 * Host tests for the Marbles-style control-rate event generator. */
#include <stdio.h>
#include "../firmware/src/marbles_engine.h"
static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++fails; } } while (0)

static void test_determinism_gate_and_bounds(void)
{
    marbles_control_t c; marbles_engine_t a, b; marbles_event_t x, y;
    unsigned i, gates = 0u;
    marbles_control_init(&c);
    c.value[MARBLES_RANDOM_T] = 65535u;
    c.value[MARBLES_CLOCK_JITTER] = 65535u;
    marbles_engine_init(&a, 12345u); marbles_engine_init(&b, 12345u);
    for (i = 0; i < 256u; ++i) {
        x = marbles_engine_next(&a, &c, 48000u);
        y = marbles_engine_next(&b, &c, 48000u);
        CHECK(x.pulse == 1u && x.gate == 1u);
        CHECK(x.note >= 36u && x.note <= 127u);
        CHECK(x.interval_samples >= 1u && x.interval_samples <= 72000u);
        CHECK(x.step < marbles_control_steps(&c));
        CHECK(x.note == y.note && x.gate == y.gate &&
              x.interval_samples == y.interval_samples && x.step == y.step);
        gates += x.gate;
    }
    CHECK(gates == 256u);
}

static void test_rate_and_sequence_length(void)
{
    marbles_control_t c; marbles_engine_t e; marbles_event_t x;
    marbles_control_init(&c);
    c.value[MARBLES_CLOCK_STEPS] = 0u;
    CHECK(marbles_control_steps(&c) == 1u);
    c.value[MARBLES_CLOCK_STEPS] = 65535u;
    CHECK(marbles_control_steps(&c) == 32u);

    c.value[MARBLES_CLOCK_STEPS] = 14745u;
    c.value[MARBLES_CLOCK_RATE] = 0u;
    marbles_engine_init(&e, 7u);
    x = marbles_engine_next(&e, &c, 48000u);
    CHECK(x.interval_samples == 192000u); /* RATE minimum: quarter speed */
    c.value[MARBLES_CLOCK_RATE] = 65535u;
    marbles_engine_init(&e, 7u);
    x = marbles_engine_next(&e, &c, 48000u);
    CHECK(x.interval_samples == 12000u);  /* RATE maximum: four times speed */
}

static void test_pitch_extremes(void)
{
    marbles_control_t c; marbles_engine_t e; marbles_event_t x;
    marbles_control_init(&c);
    c.value[MARBLES_RANDOM_SPREAD] = 0u;
    c.value[MARBLES_RANDOM_BIAS] = 0u;
    marbles_engine_init(&e, 11u);
    x = marbles_engine_next(&e, &c, 48000u);
    CHECK(x.note == 36u);
    c.value[MARBLES_RANDOM_BIAS] = 65535u;
    marbles_engine_init(&e, 11u);
    x = marbles_engine_next(&e, &c, 48000u);
    CHECK(x.note == 84u);
}

static void test_deja_vu_replays_complete_loop(void)
{
    marbles_control_t c; marbles_engine_t e;
    marbles_event_t first[8], replay;
    unsigned i;
    marbles_control_init(&c);
    c.value[MARBLES_CLOCK_STEPS] = 14745u; /* eight steps */
    c.value[MARBLES_RANDOM_T] = 32768u;
    c.value[MARBLES_RANDOM_DEJA_VU] = 0u;
    marbles_engine_init(&e, 0x12345678u);
    for (i = 0; i < 8u; ++i)
        first[i] = marbles_engine_next(&e, &c, 48000u);
    CHECK(e.memory_count == 8u && e.step == 0u);

    c.value[MARBLES_RANDOM_DEJA_VU] = 65535u;
    for (i = 0; i < 8u; ++i) {
        replay = marbles_engine_next(&e, &c, 48000u);
        CHECK(replay.note == first[i].note);
        CHECK(replay.gate == first[i].gate);
        CHECK(replay.step == first[i].step);
    }
}

static void test_jitter_and_disabled_silence(void)
{
    marbles_control_t c; marbles_engine_t e; marbles_event_t x;
    unsigned i;
    uint32_t nominal, rate;
    marbles_control_init(&c);
    c.value[MARBLES_CLOCK_RATE] = 32768u;
    c.value[MARBLES_CLOCK_JITTER] = 65535u;
    rate = 16384u + (uint32_t)(((uint64_t)c.value[MARBLES_CLOCK_RATE] * 245760u) / 65535u);
    nominal = (uint32_t)(((uint64_t)48000u * 65536u) / rate);
    marbles_engine_init(&e, 99u);
    for (i = 0; i < 512u; ++i) {
        x = marbles_engine_next(&e, &c, 48000u);
        CHECK(x.interval_samples >= nominal - nominal / 2u);
        CHECK(x.interval_samples <= nominal + nominal / 2u);
    }
    c.enabled = 0u;
    x = marbles_engine_next(&e, &c, 48000u);
    CHECK(x.pulse == 0u && x.gate == 0u);
}

int main(void)
{
    marbles_control_t c; marbles_engine_t e; marbles_event_t x;
    test_determinism_gate_and_bounds();
    test_rate_and_sequence_length();
    test_pitch_extremes();
    test_deja_vu_replays_complete_loop();
    test_jitter_and_disabled_silence();

    marbles_control_init(&c);
    c.value[MARBLES_RANDOM_T] = 0u;
    marbles_engine_init(&e, 7u);
    x = marbles_engine_next(&e, &c, 48000u);
    CHECK(x.gate == 0u && x.pulse == 1u);
    if (fails) return 1;
    puts("Marbles event generator: all tests passed");
    return 0;
}
