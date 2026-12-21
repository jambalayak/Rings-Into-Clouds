#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_midi_clock_sample_phase.h"

int main(void)
{
    ric_midi_clock_sample_phase_t s;
    const uint32_t unit = 100u;
    ric_midi_clock_sample_phase_init(&s, unit, 1000u);

    /* First pulse establishes the origin; the nominal interval interpolates
     * until the second pulse provides a measured interval. */
    ric_midi_clock_sample_phase_pulse(&s, 1000u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1250u) == 25u);
    assert(ric_midi_clock_sample_phase_advance(&s, 2000u) == 74u);
    ric_midi_clock_sample_phase_pulse(&s, 2000u);
    assert(s.interval_ticks == 1000u);
    assert(s.pos == unit);
    assert(ric_midi_clock_sample_phase_advance(&s, 2000u) == 1u);

    /* Exact rational interpolation and monotonic incremental rendering. */
    assert(ric_midi_clock_sample_phase_advance(&s, 2250u) == 25u);
    assert(ric_midi_clock_sample_phase_advance(&s, 2500u) == 25u);
    assert(ric_midi_clock_sample_phase_advance(&s, 2999u) == 49u);
    assert(ric_midi_clock_sample_phase_advance(&s, 3000u) == 0u);
    ric_midi_clock_sample_phase_pulse(&s, 3000u);
    assert(s.pos == 2u * unit);
    assert(ric_midi_clock_sample_phase_advance(&s, 3000u) == 1u);

    /* Timer wrap: unsigned deltas preserve the measured interval. */
    ric_midi_clock_sample_phase_init(&s, unit, 32u);
    ric_midi_clock_sample_phase_pulse(&s, 0xfffffff0u);
    assert(ric_midi_clock_sample_phase_advance(&s, 0x00000010u) == 99u);
    ric_midi_clock_sample_phase_pulse(&s, 0x00000010u);
    assert(s.interval_ticks == 32u);
    assert(ric_midi_clock_sample_phase_advance(&s, 0x00000010u) == 1u);
    assert(ric_midi_clock_sample_phase_advance(&s, 0x00000020u) == 50u);

    /* A missing pulse clamps immediately before its next boundary. */
    assert(ric_midi_clock_sample_phase_advance(&s, 0x00000030u) == 49u);
    assert(s.rendered == 199u);

    /* Duplicate and stale timestamps are ignored without rewinding origin. */
    ric_midi_clock_sample_phase_init(&s, unit, 100u);
    ric_midi_clock_sample_phase_pulse(&s, 1000u);
    ric_midi_clock_sample_phase_pulse(&s, 1000u);
    assert(s.pos == unit); /* coincident but distinct pulse is still counted */
    assert(s.last_pulse_ticks == 1000u);
    ric_midi_clock_sample_phase_pulse(&s, 900u);
    assert(s.pos == unit); /* stale/out-of-order pulse is ignored */
    assert(s.last_pulse_ticks == 1000u);
    assert(s.interval_ticks == 100u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1050u) == 150u);
    ric_midi_clock_sample_phase_pulse(&s, 1100u);
    assert(s.pos == 2u * unit);
    assert(s.last_pulse_ticks == 1100u);
    assert(s.interval_ticks == 100u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1050u) == 0u);
    assert(s.rendered == 150u); /* stale advance cannot jump to the next edge */

    /* Preserve the runtime's 8–80 ms measured-interval acceptance window.
     * Rejected fast/slow intervals still advance one pulse and move the
     * timestamp origin, while interpolation retains the last valid interval. */
    ric_midi_clock_sample_phase_init(&s, unit, 1000u);
    ric_midi_clock_sample_phase_pulse_filtered(&s, 10000u, 800u, 8000u);
    ric_midi_clock_sample_phase_pulse_filtered(&s, 10500u, 800u, 8000u);
    assert(s.pos == unit && s.last_pulse_ticks == 10500u);
    assert(s.interval_ticks == 1000u); /* too fast: retain nominal */
    ric_midi_clock_sample_phase_pulse_filtered(&s, 11500u, 800u, 8000u);
    assert(s.pos == 2u * unit && s.interval_ticks == 1000u);
    ric_midi_clock_sample_phase_pulse_filtered(&s, 20000u, 800u, 8000u);
    assert(s.pos == 3u * unit && s.interval_ticks == 1000u); /* too slow */
    ric_midi_clock_sample_phase_pulse_filtered(&s, 25000u, 800u, 8000u);
    assert(s.pos == 4u * unit && s.interval_ticks == 5000u);

    /* Start returns to step zero; Continue retains the rendered phase. */
    ric_midi_clock_sample_phase_init(&s, unit, 100u);
    ric_midi_clock_sample_phase_pulse(&s, 1000u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1050u) == 50u);
    ric_midi_clock_sample_phase_start(&s, unit, 100u);
    assert(s.pos == 0u && s.rendered == 0u && !s.have_pulse);
    assert(ric_midi_clock_sample_phase_advance(&s, 1100u) == 0u);
    ric_midi_clock_sample_phase_pulse(&s, 1200u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1250u) == 50u);
    ric_midi_clock_sample_phase_continue(&s, unit, 100u);
    assert(s.pos == 50u && s.rendered == 50u && !s.have_pulse);
    assert(ric_midi_clock_sample_phase_advance(&s, 1300u) == 0u);
    ric_midi_clock_sample_phase_pulse(&s, 1400u);
    assert(s.pos == 50u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1450u) == 50u);
    assert(s.rendered == 100u);

    /* A tempo change updates only the next interpolation interval. The
     * accumulated musical position stays continuous across faster and
     * slower pulse spacing. */
    ric_midi_clock_sample_phase_init(&s, unit, 100u);
    ric_midi_clock_sample_phase_pulse(&s, 1000u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1050u) == 50u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1100u) == 49u);
    ric_midi_clock_sample_phase_pulse(&s, 1100u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1100u) == 1u);
    assert(s.rendered == 100u);

    assert(ric_midi_clock_sample_phase_advance(&s, 1150u) == 50u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1200u) == 49u);
    ric_midi_clock_sample_phase_pulse(&s, 1200u);
    assert(s.interval_ticks == 100u);
    assert(s.pos == 2u * unit);
    assert(ric_midi_clock_sample_phase_advance(&s, 1200u) == 1u);
    assert(s.rendered == 200u);

    /* Faster clock: 80 ticks per pulse. */
    assert(ric_midi_clock_sample_phase_advance(&s, 1240u) == 40u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1280u) == 40u);
    ric_midi_clock_sample_phase_pulse(&s, 1280u);
    assert(s.interval_ticks == 80u);
    assert(s.pos == 3u * unit);
    assert(ric_midi_clock_sample_phase_advance(&s, 1280u) == 20u);
    assert(s.rendered == 300u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1320u) == 50u);
    assert(s.rendered == 350u);

    /* Slower clock: 120 ticks per pulse. */
    assert(ric_midi_clock_sample_phase_advance(&s, 1400u) == 49u);
    ric_midi_clock_sample_phase_pulse(&s, 1400u);
    assert(s.interval_ticks == 120u);
    assert(s.pos == 4u * unit);
    assert(ric_midi_clock_sample_phase_advance(&s, 1400u) == 1u);
    assert(s.rendered == 400u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1460u) == 50u);
    assert(s.rendered == 450u);

    /* Multiple pulses in one block remain ordered and land on exact edges. */
    ric_midi_clock_sample_phase_init(&s, unit, 100u);
    ric_midi_clock_sample_phase_pulse(&s, 100u);
    assert(ric_midi_clock_sample_phase_advance(&s, 200u) == 99u);
    ric_midi_clock_sample_phase_pulse(&s, 200u);
    assert(ric_midi_clock_sample_phase_advance(&s, 200u) == 1u);
    assert(ric_midi_clock_sample_phase_advance(&s, 225u) == 25u);
    assert(ric_midi_clock_sample_phase_advance(&s, 300u) == 74u);
    ric_midi_clock_sample_phase_pulse(&s, 300u);
    assert(ric_midi_clock_sample_phase_advance(&s, 300u) == 1u);
    assert(ric_midi_clock_sample_phase_advance(&s, 325u) == 25u);

    puts("MIDI CLOCK SAMPLE PHASE: PASS");
    return 0;
}
