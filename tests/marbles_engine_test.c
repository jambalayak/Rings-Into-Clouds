/* SPDX-License-Identifier: GPL-3.0-only
 * Host tests for the Marbles control-rate event generator. */
#include <stdio.h>
#include "../firmware/src/marbles_engine.h"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); ++fails; } } while (0)

static void test_control_length_and_steps_scaling(void)
{
    marbles_control_t c;
    uint32_t v;
    marbles_control_init(&c);
    for (v = 0u; v <= 65535u; ++v) {
        uint32_t expected = 1u + (v * 31u + 32767u) / 65535u;
        c.value[MARBLES_CLOCK_LENGTH] = (uint16_t)v;
        c.value[MARBLES_CLOCK_STEPS] = (uint16_t)v;
        CHECK(marbles_control_length(&c) == expected);
        CHECK(marbles_control_steps(&c) == expected);
    }
}

static void test_run_control(void)
{
    marbles_control_t c;
    marbles_control_init(&c);
    CHECK(c.bank == MARBLES_BANK_RUN);
    CHECK(c.enabled == 1u);
    marbles_control_toggle_enabled(&c);
    CHECK(c.enabled == 0u);
    marbles_control_toggle_enabled(&c);
    CHECK(c.enabled == 1u);
    marbles_control_select_bank(&c, MARBLES_BANK_CLOCK);
    CHECK(c.bank == MARBLES_BANK_CLOCK);
    CHECK(marbles_control_param(MARBLES_BANK_CLOCK, 0u) == MARBLES_CLOCK_RATE);
    CHECK(marbles_control_param(MARBLES_BANK_CLOCK, 0u) == MARBLES_CLOCK_RATE);
    CHECK(marbles_control_param(MARBLES_BANK_CLOCK, 1u) == MARBLES_CLOCK_JITTER);
    CHECK(marbles_control_param(MARBLES_BANK_CLOCK, 2u) == MARBLES_CLOCK_LENGTH);
    CHECK(marbles_control_param(MARBLES_BANK_CLOCK, 3u) == MARBLES_CLOCK_STEPS);
    CHECK(marbles_control_param(MARBLES_BANK_RUN, 0u) == MARBLES_PARAM_COUNT);
    CHECK(marbles_control_param(255u, 0u) == MARBLES_PARAM_COUNT);
}

static void test_rate_and_jitter_bounds(void)
{
    marbles_control_t c;
    marbles_engine_t e;
    marbles_event_t ev;
    marbles_control_init(&c);
    c.value[MARBLES_CLOCK_JITTER] = 0u;

    marbles_engine_init(&e, 1u);
    c.value[MARBLES_CLOCK_RATE] = 0u;
    ev = marbles_engine_next(&e, &c, 16000u);
    CHECK(ev.interval_samples == 64000u);
    CHECK(ev.pulse == 1u);

    marbles_engine_init(&e, 1u);
    c.value[MARBLES_CLOCK_RATE] = 65535u;
    ev = marbles_engine_next(&e, &c, 16000u);
    CHECK(ev.interval_samples == 4000u);

    c.value[MARBLES_CLOCK_JITTER] = 65535u;
    marbles_engine_init(&e, 7u);
    ev = marbles_engine_next(&e, &c, 16000u);
    CHECK(ev.interval_samples >= 2000u);
    CHECK(ev.interval_samples <= 6000u);
}

static void test_sequence_length_and_memory(void)
{
    marbles_control_t c;
    marbles_engine_t e;
    marbles_event_t ev;
    uint32_t i, len;

    marbles_control_init(&c);
    c.value[MARBLES_CLOCK_STEPS] = 0u;
    marbles_engine_init(&e, 123u);
    ev = marbles_engine_next(&e, &c, 12000u);
    CHECK(ev.step == 0u);
    CHECK(e.step == 0u);
    CHECK(e.memory_count == 1u);

    c.value[MARBLES_CLOCK_STEPS] = 65535u;
    marbles_engine_init(&e, 123u);
    len = marbles_control_steps(&c);
    CHECK(len == MARBLES_SEQUENCE_MAX);
    for (i = 0u; i < 2u * len; ++i) {
        ev = marbles_engine_next(&e, &c, 12000u);
        CHECK(ev.step == i % len);
        CHECK(ev.note >= 36u && ev.note <= 127u);
        CHECK(ev.gate <= 1u);
        CHECK(ev.pulse == 1u);
    }
    CHECK(e.memory_count == MARBLES_SEQUENCE_MAX);
    CHECK(e.step == 0u);
}

static void test_length_bounds_memory_and_deja_vu(void)
{
    marbles_control_t c;
    marbles_engine_t e;
    marbles_event_t first[8], replay;
    uint32_t i;

    marbles_control_init(&c);
    c.value[MARBLES_CLOCK_STEPS] = (uint16_t)((7u * 65535u) / 31u);
    c.value[MARBLES_CLOCK_LENGTH] = (uint16_t)((3u * 65535u) / 31u);
    c.value[MARBLES_RANDOM_DEJA_VU] = 0u;
    c.value[MARBLES_CLOCK_JITTER] = 0u;
    CHECK(marbles_control_length(&c) == 4u);
    marbles_engine_init(&e, 0xA51CEu);

    /* Eight active steps use only four remembered random values. */
    for (i = 0u; i < 8u; ++i)
        first[i] = marbles_engine_next(&e, &c, 10000u);
    CHECK(e.memory_count == 4u);

    /* At full Deja Vu, the four remembered positions replay; later steps
     * remain outside the configured memory window. */
    c.value[MARBLES_RANDOM_DEJA_VU] = 65535u;
    for (i = 0u; i < 8u; ++i) {
        replay = marbles_engine_next(&e, &c, 10000u);
        if (i < 4u) {
            CHECK(replay.note == first[i].note);
            CHECK(replay.gate == first[i].gate);
        }
    }
    CHECK(e.memory_count == 4u);

    /* Shrinking LENGTH immediately bounds the retained memory count. */
    c.value[MARBLES_CLOCK_LENGTH] = 0u;
    (void)marbles_engine_next(&e, &c, 10000u);
    CHECK(marbles_control_length(&c) == 1u);
    CHECK(e.memory_count == 1u);
}

static void test_deja_vu_replays_stored_loop(void)
{
    marbles_control_t c;
    marbles_engine_t e;
    marbles_event_t first[8], replay;
    uint32_t i;

    marbles_control_init(&c);
    c.value[MARBLES_CLOCK_STEPS] = (uint16_t)((7u * 65535u) / 31u);
    c.value[MARBLES_RANDOM_DEJA_VU] = 0u;
    c.value[MARBLES_CLOCK_JITTER] = 0u;
    marbles_engine_init(&e, 0x12345678u);
    for (i = 0u; i < 8u; ++i)
        first[i] = marbles_engine_next(&e, &c, 10000u);

    marbles_engine_init(&e, 0x12345678u);
    for (i = 0u; i < 8u; ++i)
        (void)marbles_engine_next(&e, &c, 10000u);
    c.value[MARBLES_RANDOM_DEJA_VU] = 65535u;
    for (i = 0u; i < 8u; ++i) {
        replay = marbles_engine_next(&e, &c, 10000u);
        CHECK(replay.note == first[i].note);
        CHECK(replay.gate == first[i].gate);
        CHECK(replay.step == first[i].step);
    }
}

static void test_gate_probability_and_determinism(void)
{
    marbles_control_t c;
    marbles_engine_t a, b;
    marbles_event_t ea, eb;
    uint32_t i;

    marbles_control_init(&c);
    c.value[MARBLES_RANDOM_T] = 0u;
    marbles_engine_init(&a, 99u);
    for (i = 0u; i < 32u; ++i) {
        ea = marbles_engine_next(&a, &c, 9000u);
        CHECK(ea.gate == 0u);
    }

    c.value[MARBLES_RANDOM_T] = 65535u;
    marbles_engine_init(&a, 99u);
    marbles_engine_init(&b, 99u);
    for (i = 0u; i < 32u; ++i) {
        ea = marbles_engine_next(&a, &c, 9000u);
        eb = marbles_engine_next(&b, &c, 9000u);
        CHECK(ea.gate == 1u);
        CHECK(ea.note == eb.note);
        CHECK(ea.gate == eb.gate);
        CHECK(ea.interval_samples == eb.interval_samples);
        CHECK(ea.step == eb.step);
    }
}

static void test_disabled_and_invalid_inputs(void)
{
    marbles_control_t c;
    marbles_engine_t e;
    marbles_event_t ev;

    marbles_control_init(&c);
    marbles_engine_init(&e, 42u);
    c.enabled = 0u;
    ev = marbles_engine_next(&e, &c, 10000u);
    CHECK(ev.interval_samples == 0u && ev.pulse == 0u);
    CHECK(e.step == 0u && e.memory_count == 0u);

    c.enabled = 1u;
    ev = marbles_engine_next(&e, &c, 0u);
    CHECK(ev.interval_samples == 0u && ev.pulse == 0u);
    CHECK(e.step == 0u && e.memory_count == 0u);
    CHECK(marbles_engine_next(NULL, &c, 10000u).pulse == 0u);
    CHECK(marbles_engine_next(&e, NULL, 10000u).pulse == 0u);
}

int main(void)
{
    test_control_length_and_steps_scaling();
    test_run_control();
    test_rate_and_jitter_bounds();
    test_sequence_length_and_memory();
    test_length_bounds_memory_and_deja_vu();
    test_deja_vu_replays_stored_loop();
    test_gate_probability_and_determinism();
    test_disabled_and_invalid_inputs();
    if (fails) return 1;
    puts("Marbles control-rate generator: all tests passed");
    return 0;
}
