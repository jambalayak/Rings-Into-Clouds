// SPDX-License-Identifier: GPL-3.0-only
// Host tests for Rings-only stereo staging into an in-place Clouds callback.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_clouds_stereo_stage.h"

typedef struct {
    uint32_t calls;
    int32_t add_left;
    int32_t add_right;
} clouds_probe_t;

static void clouds_process_probe(ric_stereo_q15_buffer_t* buffer,
                                 uint32_t frames, void* opaque) {
    clouds_probe_t* probe = (clouds_probe_t*)opaque;
    ++probe->calls;
    for (uint32_t i = 0u; i < frames; ++i) {
        int32_t l = buffer->samples[2u * i] + probe->add_left;
        int32_t r = buffer->samples[2u * i + 1u] + probe->add_right;
        if (l > 32767) l = 32767;
        if (l < -32768) l = -32768;
        if (r > 32767) r = 32767;
        if (r < -32768) r = -32768;
        buffer->samples[2u * i] = (int16_t)l;
        buffer->samples[2u * i + 1u] = (int16_t)r;
    }
}

static void test_rings_only_stereo_stage(void) {
    int32_t left[4] = {-40000, -100, 200, 40000};
    int32_t right[4] = {40000, 100, -200, -40000};
    ric_stereo_q15_buffer_t scratch = {{0}};
    clouds_probe_t probe = {0u, 50, -25};

    assert(ric_clouds_process_stereo_accum_prototype(
        left, right, 4u, &scratch, clouds_process_probe, &probe) == 0);
    assert(probe.calls == 1u);
    assert(left[0] == -32718 && right[0] == 32742);
    assert(left[1] == -50 && right[1] == 75);
    assert(left[2] == 250 && right[2] == -225);
    assert(left[3] == 32767 && right[3] == -32768);

    /* A dry/bypass callback leaves the exact converted stereo contribution. */
    probe.add_left = 0;
    probe.add_right = 0;
    assert(ric_clouds_process_stereo_accum_prototype(
        left, right, 4u, &scratch, clouds_process_probe, &probe) == 0);
    assert(probe.calls == 2u);
    assert(left[0] == -32718 && right[0] == 32742);
    assert(left[3] == 32767 && right[3] == -32768);
}

static void test_rings_only_stereo_stage_preflight(void) {
    int32_t left[4] = {1, 2, 3, 4};
    int32_t right[4] = {5, 6, 7, 8};
    ric_stereo_q15_buffer_t scratch = {{0}};
    clouds_probe_t probe = {0u, 100, 100};
    assert(ric_clouds_process_stereo_accum_prototype(
        left, right, 33u, &scratch, clouds_process_probe, &probe) == -1);
    assert(ric_clouds_process_stereo_accum_prototype(
        left, right, 4u, &scratch, 0, &probe) == -1);
    assert(ric_clouds_process_stereo_accum_prototype(
        left, left, 4u, &scratch, clouds_process_probe, &probe) == -1);
    assert(probe.calls == 0u);
    assert(left[0] == 1 && right[0] == 5 && left[3] == 4 && right[3] == 8);
}

int main(void) {
    test_rings_only_stereo_stage();
    test_rings_only_stereo_stage_preflight();
    puts("Rings-only Clouds stereo stage: in-place Q15 staging, dry path and preflight passed.");
    return 0;
}
