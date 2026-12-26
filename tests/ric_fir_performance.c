/* SPDX-License-Identifier: GPL-3.0-only
 * Compile the exact production converter twice, with the sole coefficient
 * representation difference. Host times are not PI32v2 or Harbor times. */
#include "rings_rate_adapter.h"

__attribute__((noinline))
uint32_t ric_fir_bench_push(ric_rate_converter_t *s, float l, float r,
                           float *ol, float *orr)
{
    return ric_rate_converter_push(s, l, r, ol, orr);
}

#ifndef RIC_RATE_TARGET_PROBE
#include <assert.h>
#include <stdio.h>
#include <time.h>
#include <string.h>
#define FRAMES 480000u
static uint32_t hash_float(uint32_t hash, float v) {
    uint32_t u;
    memcpy(&u, &v, sizeof u);
    return (hash ^ u) * 16777619u;
}
int main(void) {
    ric_rate_converter_t s;
    ric_rate_converter_init(&s, 1);
    uint32_t rng = 1, hash = 2166136261u, count = 0;
    clock_t start = clock();
    for (uint32_t i = 0; i < FRAMES; ++i) {
        rng = rng * 1664525u + 1013904223u;
        float l = (float)(rng >> 16) / 32768.0f - 1.0f;
        rng = rng * 1664525u + 1013904223u;
        float r = (float)(rng >> 16) / 32768.0f - 1.0f;
        float ol[2], orr[2];
        uint32_t n = ric_fir_bench_push(&s, l, r, ol, orr);
        for (uint32_t j = 0; j < n; ++j) {
            hash = hash_float(hash, ol[j]);
            hash = hash_float(hash, orr[j]);
        }
        count += n;
    }
    double sec = (double)(clock() - start) / CLOCKS_PER_SEC;
    assert(count == 441177u);
    printf("FIR variant=%u frames=%u hash=%08x host_seconds=%.6f\n",
           RIC_RATE_FIR_PRECOMPUTED, count, hash, sec);
    return 0;
}
#endif
