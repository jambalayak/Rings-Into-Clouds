#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_midi_grid_timeline.h"

static void constant_tempo_split(uint32_t quarter, uint32_t div_den)
{
    uint32_t whole_rem = 17321u, split_rem = whole_rem;
    uint32_t whole = ric_midi_grid_advance_segment(&whole_rem, 2000u, quarter, div_den);
    uint32_t a = ric_midi_grid_advance_segment(&split_rem, 800u, quarter, div_den);
    uint32_t b = ric_midi_grid_advance_segment(&split_rem, 1200u, quarter, div_den);
    assert(a + b == whole);
    assert(split_rem == whole_rem);
}

int main(void)
{
    uint32_t rem, scaled;
    constant_tempo_split(22050u, 0u);
    constant_tempo_split(22050u, 3u);
    constant_tempo_split(29400u, 0u);
    constant_tempo_split(29400u, 5u);

    /* The pre-boundary phase uses the old tempo, then is rescaled with its
     * fractional carry at the boundary. The post-boundary phase uses the new
     * tempo. For this exact 120 -> 90 BPM ratio, the result matches one
     * aggregate conversion at the new tempo. */
    rem = 0u;
    {
        uint32_t before = ric_midi_grid_advance_segment(&rem, 800u, 22050u, 0u);
        before = ric_midi_grid_scale_phase(before, 29400u, 22050u, &rem);
        uint32_t after = ric_midi_grid_advance_segment(&rem, 1200u, 29400u, 0u);
        assert(before == 980u);
        assert(after == 1470u);
        assert(before + after == 2450u);
    }

    rem = 0u;
    assert(ric_midi_grid_advance_segment(&rem, 2000u, 29400u, 0u) == 2450u);

    /* Fractional phase is scaled together with its carry, preserving the
     * firmware's round-to-nearest rule at the tempo boundary. */
    rem = 12345u;
    scaled = ric_midi_grid_scale_phase(1234u, 1837u, 1378u, &rem);
    {
        uint64_t expected = (uint64_t)1234u * 24000u + 12345u;
        expected = (expected * 1837u + 1378u / 2u) / 1378u;
        assert(scaled == expected / 24000u);
        assert(rem == expected % 24000u);
    }

    /* Scaling and then advancing at the new tempo must retain a bounded carry. */
    (void)ric_midi_grid_advance_segment(&rem, 1000u, 29400u, 0u);
    assert(rem < 24000u);

    /* External-clock phase thresholds map to the first sample at or after
     * the crossing. The grid remainder participates in the interpolation. */
    {
        uint32_t at = 99u;
        assert(ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 0u, 0u, 50u, 64u, 1u, &at) && at == 0u);
        assert(ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 1u, 0u, 50u, 64u, 1u, &at) && at == 1u);
        assert(ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 50u, 0u, 50u, 64u, 1u, &at) && at == 25u);
        assert(ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 100u, 0u, 50u, 64u, 1u, &at) && at == 50u);
        at = 99u;
        assert(!ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 100u, 0u, 50u, 64u, 0u, &at) && at == 99u);
        assert(ric_midi_grid_threshold_sample_offset(
            10u, 0u, 10u, 0u, 10u, 17u, 17u, 64u, 0u, &at) && at == 17u);
        assert(ric_midi_grid_threshold_sample_offset(
            10u, 23000u, 11u, 0u, 11u, 17u, 18u, 64u, 1u, &at) && at == 18u);
        at = 99u;
        assert(!ric_midi_grid_threshold_sample_offset(
            10u, 23000u, 11u, 0u, 11u, 17u, 18u, 64u, 0u, &at) && at == 99u);
        assert(ric_midi_grid_threshold_sample_offset(
            10u, 23000u, 11u, 12000u, 11u, 17u, 18u, 64u, 1u, &at) && at == 18u);
        at = 99u;
        assert(!ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 99u, 10u, 64u, 64u, 0u, &at) && at == 99u);
        assert(!ric_midi_grid_threshold_sample_offset(
            0u, 0u, 100u, 0u, 100u, 10u, 64u, 64u, 0u, &at) && at == 99u);
    }


    /* Convert a sequencer sample-phase threshold through the exact external
     * grid accumulator, then locate it in the real audio segment. */
    {
        uint32_t at = 99u;
        assert(ric_midi_grid_sample_threshold_offset(
            0u, 240u, 24000u, 0u, 120u, 0u, 64u, 64u, 0u, &at));
        assert(at == 32u);
        assert(ric_midi_grid_sample_threshold_offset(
            12000u, 240u, 24000u, 0u, 1u, 0u, 64u, 64u, 0u, &at));
        assert(at == 1u);
        assert(ric_midi_grid_sample_threshold_offset(
            0u, 240u, 24000u, 3u, 120u, 0u, 64u, 64u, 0u, &at));

        assert(at == 32u); /* DIV quantisation is applied before inversion */
        /* Fractional carry is in converted-sample units, not MIDI-grid
         * units. At half a sample per grid tick, one tick reaches sample
         * phase 1 and maps to one third of this 64-sample audio segment. */
        assert(ric_midi_grid_sample_threshold_offset(
            12000u, 3u, 12000u, 0u, 1u, 0u, 64u, 64u, 0u, &at));
        assert(at == 22u);
        /* A threshold reached at an external-clock segment's exclusive
         * end must not be emitted there. It is already due at offset zero
         * when the next chronological segment begins. */
        {
            uint32_t carry = 0u;
            uint32_t first_phase = ric_midi_grid_advance_segment(
                &carry, 120u, 24000u, 0u);
            assert(first_phase == 120u);
            assert(!ric_midi_grid_sample_threshold_offset(
                0u, 120u, 24000u, 0u, 120u,
                0u, 32u, 64u, 0u, &at));
            assert(ric_midi_grid_sample_threshold_offset(
                carry, 0u, 24000u, 0u, 0u,
                32u, 64u, 64u, 0u, &at));
            assert(at == 32u);
        }
        /* Without carry, two grid ticks are needed to reach sample phase 1. */
        assert(ric_midi_grid_sample_threshold_offset(
            0u, 3u, 12000u, 0u, 1u, 0u, 64u, 64u, 0u, &at));
        assert(at == 43u);
        at = 99u;
        assert(!ric_midi_grid_sample_threshold_offset(
            0u, 240u, 24000u, 0u, 241u, 0u, 64u, 64u, 0u, &at));
        assert(at == 99u);
        assert(!ric_midi_grid_sample_threshold_offset(
            0u, 240u, 24000u, 0u, 240u, 0u, 64u, 64u, 0u, &at));
        assert(at == 99u); /* exact segment end is deferred */
        assert(ric_midi_grid_sample_threshold_offset(
            0u, 240u, 24000u, 0u, 240u, 0u, 64u, 80u, 1u, &at));
        assert(at == 64u); /* a non-final tempo segment may include its end */
        assert(ric_midi_grid_sample_threshold_offset(
            0u, 0u, 24000u, 0u, 0u, 7u, 7u, 80u, 0u, &at));
        assert(at == 7u); /* already due at segment start */
        at = 99u;
        assert(!ric_midi_grid_sample_threshold_offset(
            24000u, 240u, 24000u, 0u, 1u, 0u, 64u, 64u, 0u, &at));
        assert(at == 99u); /* invalid carry is rejected */
    }


    /* Non-zero segment origins must survive inversion. The same phase
     * threshold in two adjacent tempo segments must resolve to the exact
     * absolute audio-block sample, not a segment-relative offset. */
    {
        uint32_t at = 0xDEADBEEFu;
        uint32_t carry = 12000u;
        uint32_t before = ric_midi_grid_advance_segment(
            &carry, 120u, 24000u, 0u);
        assert(before == 120u && carry == 12000u);
        assert(ric_midi_grid_sample_threshold_offset(
            12000u, 120u, 24000u, 0u, 60u,
            20u, 52u, 128u, 0u, &at));
        assert(at == 36u);
        /* The first segment ends at offset 52. A threshold exactly at that
         * end is deferred when the segment is final, but included when a
         * later tempo segment follows it. */
        at = 0xDEADBEEFu;
        assert(!ric_midi_grid_sample_threshold_offset(
            0u, 120u, 24000u, 0u, 120u,
            20u, 52u, 128u, 0u, &at));
        assert(at == 0xDEADBEEFu);
        assert(ric_midi_grid_sample_threshold_offset(
            0u, 120u, 24000u, 0u, 120u,
            20u, 52u, 128u, 1u, &at));
        assert(at == 52u);
        /* A tempo change starts the next segment at the same absolute sample;
         * its already-due threshold is emitted at that segment origin. */
        assert(ric_midi_grid_sample_threshold_offset(
            0u, 0u, 29400u, 0u, 0u,
            52u, 84u, 128u, 0u, &at));
        assert(at == 52u);
    }

    /* Exhaustively verify the inverse mapper against the forward accumulator
     * for short segments. This catches off-by-one errors at fractional carries,
     * DIV quantisation boundaries, and thresholds that collapse onto one
     * converted sample. */
    {
        const uint32_t quarters[] = { 12000u, 18375u, 24000u, 29400u };
        const uint32_t divisors[] = { 0u, 3u, 5u };
        uint32_t qi, di, grid;
        for (qi = 0u; qi < sizeof quarters / sizeof quarters[0]; ++qi) {
            for (di = 0u; di < sizeof divisors / sizeof divisors[0]; ++di) {
                for (grid = 1u; grid <= 48u; ++grid) {
                    uint32_t start_rem = (grid * 997u + qi * 431u) % 24000u;
                    uint32_t end_rem = start_rem;
                    uint32_t end_phase = ric_midi_grid_advance_segment(
                        &end_rem, grid, quarters[qi], divisors[di]);
                    uint32_t threshold;
                    for (threshold = 1u; threshold <= end_phase; ++threshold) {
                        uint32_t lo = 0u, hi = grid, expected;
                        uint32_t at = 0xDEADBEEFu;
                        while (lo < hi) {
                            uint32_t mid = lo + (hi - lo) / 2u;
                            uint32_t rem = start_rem;
                            uint32_t phase = ric_midi_grid_advance_segment(
                                &rem, mid, quarters[qi], divisors[di]);
                            if (phase >= threshold) hi = mid;
                            else lo = mid + 1u;
                        }
                        expected = (uint32_t)(((uint64_t)lo * 64u + grid - 1u) / grid);
                        if (lo == grid) {
                            assert(!ric_midi_grid_sample_threshold_offset(
                                start_rem, grid, quarters[qi], divisors[di],
                                threshold, 0u, 64u, 64u, 0u, &at));
                            assert(at == 0xDEADBEEFu);
                        } else {
                            assert(ric_midi_grid_sample_threshold_offset(
                                start_rem, grid, quarters[qi], divisors[di],
                                threshold, 0u, 64u, 64u, 0u, &at));
                            assert(at == expected);
                        }
                    }
                }
            }
        }
    }

    puts("MIDI GRID TIMELINE SEGMENT HANDOFF: PASS");
    return 0;
}
