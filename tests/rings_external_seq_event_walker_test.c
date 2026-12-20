#include <assert.h>
#include <stdint.h>
#include "rings_external_seq_event_walker.h"

int main(void)
{
    ric_rings_external_seq_segment_t segment = {
        0u, 100u, 24000u, 0u, 12u, 32u, 64u, 0u
    };
    const ric_rings_external_seq_candidate_t candidates[] = {
        {135u, RIC_SEQ_WALK_RATCHET, 4u, 1u},
        {135u, RIC_SEQ_WALK_NUDGE_LATE, 4u, 0u},
        {150u, RIC_SEQ_WALK_STEP_BOUNDARY, 4u, 0u},
        {200u, RIC_SEQ_WALK_NUDGE_EARLY, 5u, 0u}
    };
    ric_seq_walk_result_t result;
    uint32_t gate = 7u;

    /* Gate and two phase events coincide at sample 19. Gate release wins;
     * the two non-gate events retain candidate order. The later boundary is
     * mapped to sample 22, while the exclusive phase end is deferred. */
    assert(ric_rings_external_seq_walk_segment(&segment, 100u,
        candidates, 4u, &gate, 0u, &result));
    assert(gate == 0u);
    assert(result.count == 4u);
    assert(result.events[0].sample_offset == 19u);
    assert(result.events[0].kind == RIC_SEQ_WALK_GATE_RELEASE);
    assert(result.events[1].sample_offset == 19u);
    assert(result.events[1].kind == RIC_SEQ_WALK_RATCHET);
    assert(result.events[2].sample_offset == 19u);
    assert(result.events[2].kind == RIC_SEQ_WALK_NUDGE_LATE);
    assert(result.events[3].sample_offset == 22u);
    assert(result.events[3].kind == RIC_SEQ_WALK_STEP_BOUNDARY);

    /* An exact-end gate is carried as zero and released at the next
     * segment's origin, before an already-due note event at that sample. */
    {
        ric_rings_external_seq_segment_t first = {
            0u, 100u, 24000u, 0u, 40u, 48u, 64u, 0u
        };
        ric_rings_external_seq_segment_t second = {
            0u, 0u, 100u, 0u, 48u, 56u, 64u, 0u
        };
        const ric_rings_external_seq_candidate_t due[] = {
            {100u, RIC_SEQ_WALK_NUDGE_LATE, 2u, 0u}
        };
        gate = 8u;
        assert(ric_rings_external_seq_walk_segment(&first, 0u,
            due, 1u, &gate, 0u, &result));
        assert(gate == 0u && result.count == 0u);
        assert(ric_rings_external_seq_walk_segment(&second, 100u,
            due, 1u, &gate, 0u, &result));
        assert(result.count == 2u);
        assert(result.events[0].sample_offset == 48u);
        assert(result.events[0].kind == RIC_SEQ_WALK_GATE_RELEASE);
        assert(result.events[1].sample_offset == 48u);
        assert(result.events[1].kind == RIC_SEQ_WALK_NUDGE_LATE);
    }

    /* Invalid candidates fail closed without committing gate state. */
    {
        const ric_rings_external_seq_candidate_t bad[] = {
            {100u, RIC_SEQ_WALK_GATE_RELEASE, 0u, 0u}
        };
        gate = 5u;
        assert(!ric_rings_external_seq_walk_segment(&segment, 100u,
            bad, 1u, &gate, 0u, &result));
        assert(gate == 5u && result.count == 0u && result.overflow);
    }
    return 0;
}
