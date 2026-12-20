#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "rings_external_seq_segment.h"

int main(void)
{
    ric_rings_external_seq_segment_t segment = {
        12000u, 120u, 24000u, 0u, 20u, 52u, 128u, 0u
    };
    uint32_t offset = 0xDEADBEEFu;
    uint32_t remainder_after = 0u, phase_advance = 0u;

    assert(ric_rings_external_seq_segment_valid(&segment));
    assert(ric_rings_external_seq_segment_advance(&segment, &remainder_after,
        &phase_advance));
    assert(phase_advance == 120u && remainder_after == 12000u);
    assert(ric_rings_external_seq_segment_offset(&segment, 60u, &offset));
    assert(offset == 36u); /* includes the non-zero absolute segment origin */
    offset = 0xDEADBEEFu;
    assert(ric_rings_external_seq_event_offset(&segment, 100u, 160u, &offset));
    assert(offset == 36u); /* absolute phase threshold is 60 samples after origin */
    offset = 0xDEADBEEFu;
    assert(ric_rings_external_seq_event_offset(&segment, 120u, 100u, &offset));
    assert(offset == 20u); /* already due at this segment's origin */

    /* A threshold exactly at a final segment's exclusive end is deferred. */
    offset = 0xDEADBEEFu;
    assert(!ric_rings_external_seq_segment_offset(&segment, 120u, &offset));
    assert(offset == 0xDEADBEEFu);

    /* The same boundary is legal when another chronological segment follows. */
    segment.include_segment_end = 1u;
    assert(ric_rings_external_seq_segment_valid(&segment));
    assert(ric_rings_external_seq_segment_offset(&segment, 120u, &offset));
    assert(offset == 52u);

    /* The following segment sees the carried threshold at its own origin. */
    segment.remainder_before = 0u;
    segment.grid_units = 0u;
    segment.sample_begin = 52u;
    segment.sample_end = 84u;
    segment.include_segment_end = 0u;
    assert(ric_rings_external_seq_segment_offset(&segment, 0u, &offset));
    assert(offset == 52u);

    /* Reject malformed or out-of-block segment coordinates without touching
     * the caller's previous output. */
    segment.sample_begin = 128u;
    offset = 0xDEADBEEFu;
    assert(!ric_rings_external_seq_segment_offset(&segment, 0u, &offset));
    assert(offset == 0xDEADBEEFu);
    segment.sample_begin = 20u;
    segment.sample_end = 128u;
    segment.include_segment_end = 1u;
    assert(!ric_rings_external_seq_segment_valid(&segment));

    /* Gate expiry before, at, and after a segment boundary. Offsets are
     * absolute within the audio block, and exact-end expiry is deferred. */
    {
        uint32_t gate, gate_offset = 0xDEADBEEFu;
        gate = 7u;
        assert(ric_rings_external_seq_gate_advance(&gate, 12u, 40u, &gate_offset));
        assert(gate == 0u && gate_offset == 47u);
        gate = 12u;
        gate_offset = 0xDEADBEEFu;
        assert(!ric_rings_external_seq_gate_advance(&gate, 12u, 40u, &gate_offset));
        assert(gate == 0u && gate_offset == 0xDEADBEEFu);
        assert(ric_rings_external_seq_gate_advance(&gate, 8u, 52u, &gate_offset));
        assert(gate == 0u && gate_offset == 52u);
        gate = 19u;
        gate_offset = 0xDEADBEEFu;
        assert(!ric_rings_external_seq_gate_advance(&gate, 12u, 40u, &gate_offset));
        assert(gate == 7u && gate_offset == 0xDEADBEEFu);
        assert(ric_rings_external_seq_gate_advance(&gate, 8u, 52u, &gate_offset));
        assert(gate == 0u && gate_offset == 59u);
        gate = 0u;
        assert(ric_rings_external_seq_gate_advance(&gate, 0u, 64u, &gate_offset));
        assert(gate_offset == 64u);
    }

    puts("EXTERNAL SEQUENCER SEGMENT CONTRACT: PASS");
    return 0;
}
