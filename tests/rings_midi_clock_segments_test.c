/* SPDX-License-Identifier: GPL-3.0-only */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "../firmware/src/rings_midi_clock_segments.h"
#include "../firmware/src/rings_midi_grid_timeline.h"

static void test_transport(void)
{
    ric_midi_clock_segments_t c;
    ric_midi_clock_segments_init(&c, 44118u, 22059u);
    ric_midi_clock_segments_start(&c);
    assert(c.running && !c.have_pulse);
    c.anchor_ticks = 123u;
    c.phase_units = 9000u;
    ric_midi_clock_segments_continue(&c);
    assert(c.running && !c.have_pulse && c.quarter_samples == 22059u && c.phase_units == 9000u);
    ric_midi_clock_segments_stop(&c);
    assert(!c.running && !c.have_pulse);
    ric_midi_clock_segments_start(&c);
    assert(c.running && c.phase_units == 0u);
    ric_midi_clock_segments_lost(&c);
    assert(!c.running && !c.have_pulse && c.tempo_pulses == 0u);
}

static void test_six_pulse_tempo_boundary(void)
{
    ric_midi_clock_segments_t c;
    ric_midi_clock_segment_t s[8];
    uint32_t p[7], step = 250000u, i;
    uint8_t n;
    ric_midi_clock_segments_init(&c, 44118u, 22059u);
    ric_midi_clock_segments_start(&c);
    for (i = 0; i < 7u; ++i) p[i] = 1000000u + i * step;
    n = ric_midi_clock_segments_process_block(&c, p[0], p, 7u, 4096u, s, 8u);
    assert(n == 2u);
    assert(s[0].sample_offset == 0u && s[0].quarter_samples == 22059u);
    /* Six intervals end at pulse 7. The new 240 BPM tempo begins at that
     * pulse's sample offset, not at the audio-block boundary. */
    assert(s[1].sample_offset == (6u * step) / RIC_MIDI_CLOCK_TICKS_PER_SAMPLE);
    assert(s[1].quarter_samples == 11030u);
    assert(c.anchor_ticks == p[6] && c.tempo_pulses == 0u);
    assert(c.phase_units == 7000u);
}

static void test_six_pulse_estimator_across_blocks(void)
{
    ric_midi_clock_segments_t c;
    ric_midi_clock_segment_t s[8];
    uint32_t p[7], i;
    uint8_t n;
    ric_midi_clock_segments_init(&c, 44118u, 22059u);
    ric_midi_clock_segments_start(&c);
    for (i = 0u; i < 7u; ++i) p[i] = 1000000u + i * 250000u;
    n = ric_midi_clock_segments_process_block(&c, p[0], p, 4u,
        2048u, s, 8u);
    assert(n == 1u && c.tempo_pulses == 3u && c.phase_units == 4000u);
    n = ric_midi_clock_segments_process_block(&c, p[4], &p[4], 3u,
        2048u, s, 8u);
    assert(n == 2u);
    assert(s[1].sample_offset == (2u * 250000u) / 544u);
    assert(s[1].quarter_samples == 11030u);
    assert(c.tempo_pulses == 0u && c.phase_units == 7000u);
}

static void test_exact_boundary_offset(void)
{
    ric_midi_clock_segments_t c;
    ric_midi_clock_segment_t s[8];
    uint32_t p[7], i;
    uint8_t n;
    ric_midi_clock_segments_init(&c, 44118u, 22059u);
    ric_midi_clock_segments_start(&c);
    p[0] = 1000000u;
    for (i = 1; i < 7u; ++i) p[i] = p[0] + i * 250000u;
    n = ric_midi_clock_segments_process_block(&c, p[6] - 100u * 544u,
        p, 7u, 256u, s, 8u);
    assert(n == 2u);
    assert(s[1].sample_offset == 100u);
}

static void test_invalid_batches_are_atomic(void)
{
    ric_midi_clock_segments_t c, before;
    ric_midi_clock_segment_t s[8];
    uint32_t bad[2] = {200u, 100u};
    ric_midi_clock_segments_init(&c, 44118u, 22059u);
    ric_midi_clock_segments_start(&c);
    before = c;
    assert(ric_midi_clock_segments_process_block(&c, 0u, bad, 2u,
        128u, s, 8u) == 0u);
    assert(c.have_pulse == before.have_pulse &&
           c.anchor_ticks == before.anchor_ticks &&
           c.quarter_samples == before.quarter_samples);
    assert(ric_midi_clock_segments_process_block(&c, 0u, bad, 2u,
        128u, s, 2u) == 0u);
    assert(!c.have_pulse);
}

static void test_fractional_carry_across_tempo_segments(void)
{
    uint32_t rem = 17321u;
    uint32_t old_part = ric_midi_grid_advance_segment(&rem, 997u, 22059u, 0u);
    uint32_t new_part = ric_midi_grid_advance_segment(&rem, 1003u, 11030u, 0u);
    uint32_t expected_rem = 17321u;
    uint64_t numerator = (uint64_t)997u * 22059u + expected_rem;
    uint32_t expected_old = (uint32_t)(numerator / RIC_MIDI_CLOCK_GRID);
    expected_rem = (uint32_t)(numerator % RIC_MIDI_CLOCK_GRID);
    numerator = (uint64_t)1003u * 11030u + expected_rem;
    assert(old_part == expected_old);
    assert(new_part == numerator / RIC_MIDI_CLOCK_GRID);
    assert(rem == numerator % RIC_MIDI_CLOCK_GRID);
    assert(rem < RIC_MIDI_CLOCK_GRID);
}

static void test_timer_wrap_and_clamping(void)
{
    uint32_t start = 0xFFFFFF00u;
    uint32_t event = start + 544u * 7u;
    assert(ric_midi_clock_ticks_to_sample_offset(start, event, 64u) == 7u);
    assert(ric_midi_clock_ticks_to_sample_offset(start, start - 544u, 64u) == 0u);
    assert(ric_midi_clock_ticks_to_sample_offset(start, start + 544u * 100u, 64u) == 64u);
}

static void test_future_pulse_does_not_advance_clock(void)
{
    ric_midi_clock_segments_t c, before;
    ric_midi_clock_segment_t s[8];
    uint32_t future = 1000000u + 5000000u;
    ric_midi_clock_segments_init(&c, 44118u, 22059u);
    ric_midi_clock_segments_start(&c);
    before = c;
    assert(ric_midi_clock_segments_process_block(&c, 1000000u,
        &future, 1u, 128u, s, 8u) == 0u);
    assert(c.have_pulse == before.have_pulse &&
           c.last_ticks == before.last_ticks &&
           c.phase_units == before.phase_units);
}

static void test_pulse_batch_across_timer_wrap(void)
{
    ric_midi_clock_segments_t c;
    ric_midi_clock_segment_t s[8];
    uint32_t p[7], i, start = 0xFFF00000u;
    uint8_t n;
    ric_midi_clock_segments_init(&c, 44118u, 22059u);
    ric_midi_clock_segments_start(&c);
    for (i = 0u; i < 7u; ++i) p[i] = start + i * 250000u;
    n = ric_midi_clock_segments_process_block(&c, start, p, 7u,
        4096u, s, 8u);
    assert(n == 2u);
    assert(s[1].sample_offset == (6u * 250000u) / 544u);
    assert(s[1].quarter_samples == 11030u);
    assert(c.last_ticks == p[6] && c.phase_units == 7000u);
}

static void test_rejected_tempo_and_pulse_order(void)
{
    ric_midi_clock_segments_t c;
    uint32_t at;
    uint8_t changed, i;
    ric_midi_clock_segments_init(&c, 44118u, 22059u);
    ric_midi_clock_segments_start(&c);
    assert(ric_midi_clock_segments_pulse(&c, 1000u, 0u, 64u, &at, &changed));
    for (i = 1u; i <= 6u; ++i)
        assert(ric_midi_clock_segments_pulse(&c, 1000u + i * 1000u,
            0u, 64u, &at, &changed));
    assert(c.quarter_samples == 22059u);
    assert(!ric_midi_clock_segments_pulse(&c, 900u, 0u, 64u, &at, &changed));
}

int main(void)
{
    test_transport();
    test_six_pulse_tempo_boundary();
    test_exact_boundary_offset();
    test_six_pulse_estimator_across_blocks();
    test_invalid_batches_are_atomic();
    test_fractional_carry_across_tempo_segments();
    test_timer_wrap_and_clamping();
    test_future_pulse_does_not_advance_clock();
    test_pulse_batch_across_timer_wrap();
    test_rejected_tempo_and_pulse_order();
    puts("MIDI CLOCK SEGMENTS: PASS");
    return 0;
}
