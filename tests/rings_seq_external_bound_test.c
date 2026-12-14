#include <assert.h>
#include <stdint.h>
#include <stdio.h>

/* Source-derived external sequencer envelope:
 * midi_clock_advance caps at GRID/2 (12,000 / 24,000 of a quarter).
 * P_SDIV's fastest division is 1/32 (DIV_DEN[3] == 8).
 * At 0..100 swing, step lengths alternate short/long and the pair sums
 * to exactly two straight periods. seq_tick can therefore cross no more
 * than four step boundaries in one maximum external-clock block.
 *
 * Each step can be played once (on-time, late, or early); the NUDGE/TIME
 * state machine can additionally make the adjacent step audible early
 * across the block edge, so reserve boundaries + 2 step-play dispatches.
 * seq_ratchet() dispatches at most one repeat per seq_tick call.
 * A step can release at most 12 old notes (3 four-note groups) and start
 * at most 12 new notes (3 groups). Gate expiry can add 3 release groups.
 */
int main(void)
{
    uint32_t bpm, max_boundaries = 0u;
    for (bpm = 40u; bpm <= 240u; ++bpm) {
        uint32_t raw_quarter = (44100u * 60u) / bpm;
        uint32_t quarter = (raw_quarter / 8u) * 8u; /* midi_grid_advance quantization */
        uint32_t base = raw_quarter / 8u; /* div_samples, DIV_DEN[3] == 8 */
        uint32_t swing = base * 100u / 250u;
        uint32_t short_step = base - swing;
        uint32_t long_step = base + swing;
        uint32_t parity;

        /* midi_grid_advance: (GRID/2 * quarter + remainder) / GRID.
         * quarter is quantized to a multiple of eight, so the max advance
         * is exactly half a quarter; the fractional carry cannot add a
         * sample because the numerator is already divisible by GRID. */
        assert((quarter / 8u) * 8u == quarter);
        assert((12000u * quarter) / 24000u == quarter / 2u);
        assert((quarter / 2u) == 4u * base);
        assert(short_step + long_step == 2u * base);

        for (parity = 0u; parity < 2u; ++parity) {
            uint32_t current_len = parity ? short_step : long_step;
            uint32_t phase;
            for (phase = 0u; phase < current_len; ++phase) {
                uint32_t elapsed = phase + 4u * base;
                uint32_t p = parity, boundaries = 0u;
                while (elapsed >= (p ? short_step : long_step)) {
                    elapsed -= p ? short_step : long_step;
                    p ^= 1u;
                    ++boundaries;
                }
                if (boundaries > max_boundaries)
                    max_boundaries = boundaries;
                assert(boundaries <= 4u);
            }
        }
    }

    assert(max_boundaries == 4u);

    {
        const uint32_t step_plays = max_boundaries + 2u;
        const uint32_t ratchet_dispatches = 1u;
        const uint32_t max_groups_per_step = 6u;
        const uint32_t gate_release_groups = 3u;
        const uint32_t groups =
            (step_plays + ratchet_dispatches) * max_groups_per_step +
            gate_release_groups;
        assert(step_plays == 6u);
        assert(groups == 45u);
        printf("external sequencer: boundaries=%u step_plays=%u ratchet=%u max_group_ops=%u\n",
               max_boundaries, step_plays, ratchet_dispatches, groups);
    }
    return 0;
}
