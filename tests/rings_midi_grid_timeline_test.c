#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "firmware/src/rings_midi_grid_timeline.h"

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

    /* The tempo boundary is exclusive to the new segment: the first 800
     * units use 120 BPM, the following 1200 use 90 BPM. */
    rem = 0u;
    {
        uint32_t before = ric_midi_grid_advance_segment(&rem, 800u, 22050u, 0u);
        uint32_t after = ric_midi_grid_advance_segment(&rem, 1200u, 29400u, 0u);
        assert(before == 735u);
        assert(after == 1470u);
        assert(before + after == 2205u);
    }

    /* A single final-tempo aggregate is deliberately different. This guards
     * against accidentally moving the tempo boundary to block start. */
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
    puts("MIDI GRID TIMELINE: PASS");
    return 0;
}
