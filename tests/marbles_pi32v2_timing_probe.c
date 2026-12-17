/* SPDX-License-Identifier: GPL-3.0-only
 * RINGS INTO CLOUDS: isolated FM-1 TIMER4 timing probe for Marbles arithmetic.
 *
 * SOURCE ONLY: this file is not included by firmware, linked, packaged, or
 * run by CI. A separately approved diagnostic harness may call
 * ric_marbles_timing_run() from an idle/non-audio task context.
 *
 * TIMER4 is a free-running 24 MHz counter. Results are raw timer ticks;
 * divide by 24 for microseconds. Unsigned subtraction handles counter wrap.
 * Do not interpret these as single-instruction latencies: each result is a
 * complete loop including loads, stores, loop control and call overhead.
 */
#include <stdint.h>
#include "../firmware/bsp/chip/fm1_time.h"
#include "../firmware/src/marbles_engine.h"

#define RIC_MARBLES_TIMING_ITERATIONS 1024u
#define RIC_MARBLES_TIMING_ROUNDS 3u

typedef struct {
    uint32_t empty[RIC_MARBLES_TIMING_ROUNDS];
    uint32_t mul32[RIC_MARBLES_TIMING_ROUNDS];
    uint32_t div32[RIC_MARBLES_TIMING_ROUNDS];
    uint32_t mul64[RIC_MARBLES_TIMING_ROUNDS];
    uint32_t div64by32[RIC_MARBLES_TIMING_ROUNDS];
    uint32_t engine[RIC_MARBLES_TIMING_ROUNDS];
    uint32_t iterations;
    uint32_t timer_hz;
    uint32_t sink;
} ric_marbles_timing_result_t;

static volatile uint32_t ric_marbles_timing_sink;

static __attribute__((noinline)) uint32_t ric_time_empty(uint32_t n)
{
    uint32_t i, acc = 0u;
    volatile uint32_t input = 0x13579BDFu;
    for (i = 0u; i < n; ++i) acc += input + i;
    ric_marbles_timing_sink = acc;
    return acc;
}

static __attribute__((noinline)) uint32_t ric_time_mul32(uint32_t n)
{
    uint32_t i, acc = 1u;
    volatile uint32_t a = 0x13579BDFu, b = 0x10203041u;
    for (i = 0u; i < n; ++i) acc ^= (a + i) * (b - i);
    ric_marbles_timing_sink = acc;
    return acc;
}

static __attribute__((noinline)) uint32_t ric_time_div32(uint32_t n)
{
    uint32_t i, acc = 1u;
    volatile uint32_t a = 0x713579BDu, b = 997u;
    for (i = 0u; i < n; ++i) acc += (a + i) / (b + (i & 31u));
    ric_marbles_timing_sink = acc;
    return acc;
}

static __attribute__((noinline)) uint32_t ric_time_mul64(uint32_t n)
{
    uint32_t i;
    uint64_t acc = 1u;
    volatile uint64_t a = UINT64_C(0x123456789ABCDEF1);
    volatile uint64_t b = UINT64_C(0x0FEDCBA987654321);
    for (i = 0u; i < n; ++i) acc ^= (a + i) * (b - i);
    ric_marbles_timing_sink = (uint32_t)acc ^ (uint32_t)(acc >> 32);
    return ric_marbles_timing_sink;
}

static __attribute__((noinline)) uint32_t ric_time_div64by32(uint32_t n)
{
    uint32_t i;
    uint64_t acc = 1u;
    volatile uint64_t numerator = UINT64_C(0x7123456789ABCDEF);
    volatile uint32_t denominator = 65521u;
    for (i = 0u; i < n; ++i)
        acc += (numerator + i) / (denominator - (i & 15u));
    ric_marbles_timing_sink = (uint32_t)acc ^ (uint32_t)(acc >> 32);
    return ric_marbles_timing_sink;
}

static __attribute__((noinline)) uint32_t ric_time_engine(uint32_t n)
{
    uint32_t i;
    marbles_engine_t engine;
    marbles_control_t control;
    marbles_event_t event;
    uint32_t acc = 0u;
    marbles_engine_init(&engine, 0x52494331u);
    marbles_control_init(&control);
    for (i = 0u; i < n; ++i) {
        event = marbles_engine_next(&engine, &control, 16000u);
        acc ^= event.interval_samples + ((uint32_t)event.note << 8)
             + ((uint32_t)event.gate << 16) + event.step;
    }
    ric_marbles_timing_sink = acc;
    return acc;
}

#define RIC_MEASURE(field, fn) do { \
    for (round = 0u; round < RIC_MARBLES_TIMING_ROUNDS; ++round) { \
        start = fm1_ticks(); \
        (void)fn(RIC_MARBLES_TIMING_ITERATIONS); \
        result->field[round] = (uint32_t)(fm1_ticks() - start); \
    } \
} while (0)

/* Call only from a diagnostic task, never from an ISR or audio callback.
 * Interrupts remain enabled; use the minimum of the three rounds to reduce
 * (not eliminate) interrupt/polling interference. No clocks or IRQ state
 * are changed. Returns 1 on success, 0 for a null result pointer. */
__attribute__((noinline))
int ric_marbles_timing_run(ric_marbles_timing_result_t *result)
{
    uint32_t round, start;
    if (!result) return 0;
    result->iterations = RIC_MARBLES_TIMING_ITERATIONS;
    result->timer_hz = 24000000u;
    RIC_MEASURE(empty, ric_time_empty);
    RIC_MEASURE(mul32, ric_time_mul32);
    RIC_MEASURE(div32, ric_time_div32);
    RIC_MEASURE(mul64, ric_time_mul64);
    RIC_MEASURE(div64by32, ric_time_div64by32);
    RIC_MEASURE(engine, ric_time_engine);
    result->sink = ric_marbles_timing_sink;
    return 1;
}
