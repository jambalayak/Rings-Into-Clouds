#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_midi_clock_sample_phase.h"

int main(void)
{
    ric_midi_clock_sample_phase_t s;
    const uint32_t unit = 100u;
    ric_midi_clock_sample_phase_init(&s, unit);

    /* First pulse establishes the origin; the next defines an interval. */
    ric_midi_clock_sample_phase_pulse(&s, 1000u);
    assert(ric_midi_clock_sample_phase_advance(&s, 1100u) == 0u);
    assert(ric_midi_clock_sample_phase_advance(&s, 2000u) == 0u);\n    ric_midi_clock_sample_phase_pulse(&s, 2000u);
    assert(s.interval_ticks == 1000u);
    assert(s.pos == unit);

    /* Exact rational interpolation and monotonic incremental rendering. */
    assert(ric_midi_clock_sample_phase_advance(&s, 2250u) == 125u);
    assert(ric_midi_clock_sample_phase_advance(&s, 2500u) == 25u);
    assert(ric_midi_clock_sample_phase_advance(&s, 2999u) == 49u);
    assert(ric_midi_clock_sample_phase_advance(&s, 3000u) == 0u);
    ric_midi_clock_sample_phase_pulse(&s, 3000u);
    assert(s.pos == 2u * unit);
    assert(ric_midi_clock_sample_phase_advance(&s, 3000u) == 1u);

    /* Timer wrap: unsigned deltas preserve the measured interval. */
    ric_midi_clock_sample_phase_init(&s, unit);
    ric_midi_clock_sample_phase_pulse(&s, 0xfffffff0u);
    assert(ric_midi_clock_sample_phase_advance(&s, 0x00000010u) == 0u);\n    ric_midi_clock_sample_phase_pulse(&s, 0x00000010u);
    assert(s.interval_ticks == 32u);
    assert(ric_midi_clock_sample_phase_advance(&s, 0x00000020u) == 50u);

    /* A late/missing pulse clamps to just before the next boundary; receiving
     * the pulse then releases the final unit without a backwards jump. */
    assert(ric_midi_clock_sample_phase_advance(&s, 0x00000030u) == 49u);
    ric_midi_clock_sample_phase_pulse(&s, 0x00000030u);
    assert(s.rendered == s.pos - unit + 99u);
    assert(ric_midi_clock_sample_phase_advance(&s, 0x00000030u) == 1u);

    /* Multiple pulses in one block: process each timestamp in FIFO order. */
    ric_midi_clock_sample_phase_init(&s, unit);
    ric_midi_clock_sample_phase_pulse(&s, 100u);
    assert(ric_midi_clock_sample_phase_advance(&s, 200u) == 0u);\n    ric_midi_clock_sample_phase_pulse(&s, 200u);
    assert(ric_midi_clock_sample_phase_advance(&s, 225u) == 125u);
    assert(ric_midi_clock_sample_phase_advance(&s, 300u) == 74u);\n    ric_midi_clock_sample_phase_pulse(&s, 300u);
    assert(ric_midi_clock_sample_phase_advance(&s, 325u) == 25u);

    puts("MIDI CLOCK SAMPLE PHASE: PASS");
    return 0;
}
